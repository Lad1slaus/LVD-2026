#include "Sem.h"

#include <cstring>
#include <map>
#include <string>

namespace Sem {
    namespace {
        using Tree::Node;
        using Type = IT::IDDATATYPE;

        Type declaredType(const Node& node) {
            return Tree::isLabel(node, LEX_UINT) ? IT::UINT : IT::CHAR;
        }

        bool isVariable(const IT::Entry& entry) {
            return entry.idtype == IT::V || entry.idtype == IT::PA;
        }

        const Node* nextArgument(const Node& node) {
            const size_t comma = Tree::findLabel(node, LEX_COMMA);
            return comma == node.children.size() ? nullptr : &node.children[comma + 1];
        }

        struct Scope {
            int id;
            std::vector<int> declarations;
        };

        struct AnalysisState {
            LT::LexTable& lt;
            IT::IdTable& it;
            Result& result;
            std::vector<Scope> scopes;
            std::map<int, std::vector<Type>> parameters;
            int nextScope = 0;
            int active = TI_NULLIDX;
            int initializing = TI_NULLIDX;
            bool validMain = false;
        };

        Type expression(AnalysisState& state, const Node& node, int position = -1);
        bool block(AnalysisState& state, const Node& firstStatement);
        bool statement(AnalysisState& state, const Node& node);

        Error::ERROR diagnostic(const AnalysisState& state, int id, int pos) {
            if (pos < 0 || pos >= state.lt.size) return Error::geterror(id);
            const LT::Entry& token = state.lt.table[pos];
            return Error::geterrorin(id, token.sn, token.col);
        }

        [[noreturn]] void fail(const AnalysisState& state, int id, int pos) {
            throw diagnostic(state, id, pos);
        }

        void openScope(AnalysisState& state) {
            state.scopes.push_back({++state.nextScope, {}});
        }

        void closeScope(AnalysisState& state) {
            for (int index : state.scopes.back().declarations) {
                const IT::Entry& entry = state.it.table[index];
                if (isVariable(entry) && !entry.used) {
                    state.result.warnings.push_back(diagnostic(state, 801, entry.idxfirstLE));
                }
            }
            state.scopes.pop_back();
        }

        const char* nameAt(const AnalysisState& state, int pos) {
            return state.it.table[state.lt.table[pos].idxTI].id;
        }

        int find(const AnalysisState& state, const Scope& scope, const char* name) {
            for (int index : scope.declarations) {
                if (std::strcmp(state.it.table[index].id, name) == 0) return index;
            }
            return TI_NULLIDX;
        }

        int declare(AnalysisState& state, const char* name, int pos, Type type, IT::IDTYPE kind) {
            const int original = IT::IsId(state.it, name);
            int index = original;
            if (index == TI_NULLIDX || state.it.table[index].iddatatype != IT::NONE || state.it.table[index].idtype != IT::V) {
                IT::Entry entry{};
                strcpy_s(entry.id, name);
                entry.idxfirstLE = pos;
                IT::Add(state.it, entry);
                index = state.it.size - 1;
            }
            IT::Entry& entry = state.it.table[index];
            if (pos >= 0) {
                entry.idxfirstLE = pos;
                state.lt.table[pos].idxTI = index;
            }
            entry.iddatatype = type;
            entry.idtype = kind;
            entry.scope = isVariable(entry) ? state.scopes.back().id : 0;
            entry.idxDefinition = -1;
            entry.idxfirstParam = TI_NULLIDX;
            state.scopes.back().declarations.push_back(index);
            return index;
        }

        void builtin(AnalysisState& state, const char* name, const std::vector<Type>& types) {
            const int index = declare(state, name, -1, IT::UINT, IT::F);
            state.parameters[index] = types;
            state.it.table[index].nparams = static_cast<int>(types.size());
            state.it.table[index].used = true;
        }

        int declareVariable(AnalysisState& state, const Node& node, IT::IDTYPE kind) {
            const int pos = node.children[1].position;
            const std::string name = nameAt(state, pos);
            if (name == "gcd" || name == "isqrt" || name == "main") fail(state, 312, pos);
            if (find(state, state.scopes.back(), name.c_str()) != TI_NULLIDX) fail(state, 302, pos);
            return declare(state, name.c_str(), pos, declaredType(node.children[0]), kind);
        }

        void registerDefinition(AnalysisState& state, const Node& node) {
            const int pos = node.children[1].position;
            const char* name = nameAt(state, pos);
            const bool main = std::strcmp(name, "main") == 0;
            if (find(state, state.scopes.back(), name) != TI_NULLIDX) fail(state, main ? 310 : 302, pos);
            const bool function = Tree::isLabel(node.children[0], LEX_FUNCTION);
            const size_t close = Tree::findLabel(node, LEX_RIGHTHESIS);
            const Type type = function ? declaredType(node.children[close + 2]) : IT::NONE;
            const int index = declare(state, name, pos, type, function ? IT::F : IT::P);
            state.it.table[index].idxDefinition = node.children[0].position;
            if (main) {
                state.result.main = &node;
                state.validMain = !function && close == 3;
            }
        }

        int resolve(AnalysisState& state, int pos) {
            const char* name = nameAt(state, pos);
            for (auto scope = state.scopes.rbegin(); scope != state.scopes.rend(); ++scope) {
                const int index = find(state, *scope, name);
                if (index == TI_NULLIDX) continue;
                if (index == state.initializing) fail(state, 301, pos);
                state.it.table[index].used = true;
                state.lt.table[pos].idxTI = index;
                return index;
            }
            fail(state, 301, pos);
        }

        void increment(AnalysisState& state, int pos) {
            const IT::Entry& target = state.it.table[resolve(state, pos)];
            if (!isVariable(target) || target.iddatatype != IT::UINT) fail(state, 308, pos);
        }

        Type call(AnalysisState& state, const Node& node, int index, IT::IDTYPE kind, int position) {
            const int pos = node.children[0].position;
            const IT::Entry& target = state.it.table[index];
            if (target.idtype != kind) fail(state, 311, pos);
            if (target.idxDefinition > pos) fail(state, 313, pos);
            if (index == state.active) fail(state, 314, pos);
            std::vector<Type> arguments;
            if (!Tree::isTerminal(node.children[2])) {
                for (const Node* arg = &node.children[2]; arg; arg = nextArgument(*arg)) {
                    arguments.push_back(expression(state, *arg, position));
                }
            }
            if (arguments.size() != static_cast<size_t>(target.nparams)) fail(state, 304, pos);
            if (arguments != state.parameters[index]) fail(state, 305, pos);
            return target.iddatatype;
        }

        Type operand(AnalysisState& state, const Node& node, int position) {
            const Node& first = node.children.front();
            const int pos = first.position;
            switch (first.symbol) {
            case LEX_ID: {
                const int index = resolve(state, pos);
                if (node.children.size() > 1 && Tree::isLabel(node.children[1], LEX_LEFTHESIS)) {
                    return call(state, node, index, IT::F, position);
                }
                if (!isVariable(state.it.table[index])) fail(state, 311, pos);
                return state.it.table[index].iddatatype;
            }
            case LEX_LITERAL: {
                IT::Entry& literal = state.it.table[state.lt.table[pos].idxTI];
                literal.used = true;
                return literal.iddatatype;
            }
            case LEX_LEFTHESIS:
                return expression(state, node.children[1]);
            case LEX_PLUSPLUS:
            case LEX_MINUSMINUS:
                increment(state, node.children[1].position);
                return IT::UINT;
            case LEX_TILDE:
                if (expression(state, node.children[1]) != IT::UINT) fail(state, 308, node.children[1].children[0].position);
                return IT::UINT;
            default:
                fail(state, 604, position);
            }
        }

        Type expression(AnalysisState& state, const Node& node, int position) {
            const int start = node.children.front().position;
            const Type head = operand(state, node, position < 0 ? start : position);
            const size_t question = Tree::findLabel(node, LEX_QUESTION);
            if (question == node.children.size()) return head;
            if (head != IT::UINT && head != IT::CHAR) fail(state, 309, start);
            const Type first = expression(state, node.children[question + 1]);
            const Type second = expression(state, node.children[question + 3]);
            if (first == second) return first;
            state.result.ternaryPromotion[node.children[question].position] =
                first == IT::CHAR ? CharPromotion::Then : CharPromotion::Else;
            return IT::UINT;
        }

        void variable(AnalysisState& state, const Node& node) {
            const int index = declareVariable(state, node, IT::V);
            if (!Tree::isLabel(node.children[2], LEX_ASSIGN)) return;
            state.initializing = index;
            const Type type = expression(state, node.children[3]);
            state.initializing = TI_NULLIDX;
            if (type != state.it.table[index].iddatatype) fail(state, 303, node.children[1].position);
        }

        void analyzeDefinition(AnalysisState& state, const Node& node) {
            const int pos = node.children[1].position;
            state.active = state.lt.table[pos].idxTI;
            IT::Entry& target = state.it.table[state.active];
            target.used = true;
            openScope(state);
            if (!Tree::isTerminal(node.children[3])) {
                auto& signature = state.parameters[state.active];
                for (const Node* param = &node.children[3]; param; param = nextArgument(*param)) {
                    const int index = declareVariable(state, *param, IT::PA);
                    signature.push_back(state.it.table[index].iddatatype);
                }
                target.nparams = static_cast<int>(signature.size());
            }
            const size_t close = Tree::findLabel(node, LEX_RIGHTHESIS);
            const Node& body = node.children[close + (target.idtype == IT::F ? 3 : 1)];
            if (!block(state, body.children.back()) && target.idtype == IT::F) fail(state, 307, pos);
            closeScope(state);
            state.active = TI_NULLIDX;
        }

        bool block(AnalysisState& state, const Node& firstStatement) {
            openScope(state);
            bool returned = false;
            for (const Node* stmt = &firstStatement; !Tree::isLabel(stmt->children[0], LEX_RIGHTBRACE);
                 stmt = &stmt->children.back()) {
                const bool ends = statement(state, *stmt);
                const Node& next = stmt->children.back().children.front();
                if (ends && !Tree::isLabel(stmt->children[0], LEX_LEFTBRACE) && !Tree::isLabel(next, LEX_RIGHTBRACE)) {
                    state.result.warnings.push_back(diagnostic(state, 802, next.position));
                }
                returned = returned || ends;
            }
            closeScope(state);
            return returned;
        }

        bool statement(AnalysisState& state, const Node& node) {
            const auto& children = node.children;
            const Node& first = children[0];
            switch (first.symbol) {
            case LEX_UINT:
            case LEX_CHAR:
                variable(state, node);
                break;
            case LEX_ID: {
                const int index = resolve(state, first.position);
                if (Tree::isLabel(children[1], LEX_ASSIGN)) {
                    const IT::Entry& target = state.it.table[index];
                    if (!isVariable(target)) fail(state, 315, first.position);
                    if (expression(state, children[2]) != target.iddatatype) fail(state, 303, first.position);
                } else {
                    call(state, node, index, IT::P, first.position);
                }
                break;
            }
            case LEX_INPUT:
                if (!isVariable(state.it.table[resolve(state, children[2].position)])) fail(state, 315, children[2].position);
                break;
            case LEX_OUTPUT:
                state.result.outputTypes[children[2].children.front().position] = expression(state, children[2]);
                break;
            case LEX_RETURN:
                if (state.it.table[state.active].idtype != IT::F || expression(state, children[1]) != state.it.table[state.active].iddatatype) {
                    fail(state, 306, first.position);
                }
                return true;
            case LEX_PLUSPLUS:
            case LEX_MINUSMINUS:
                increment(state, children[1].position);
                break;
            case LEX_IF: {
                const Type condition = expression(state, children[2]);
                if (condition != IT::UINT && condition != IT::CHAR) fail(state, 309, children[2].children[0].position);
                const bool thenReturns = block(state, children[4].children.back());
                if (Tree::isLabel(children[5], LEX_ELSE)) {
                    const bool elseReturns = block(state, children[6].children.back());
                    return thenReturns && elseReturns;
                }
                break;
            }
            case LEX_LEFTBRACE:
                return block(state, children[1]);
            default:
                fail(state, 601, first.position);
            }
            return false;
        }

        void run(AnalysisState& state, const Tree::Program& program) {
            openScope(state);
            builtin(state, "isqrt", {IT::UINT});
            builtin(state, "gcd", {IT::UINT, IT::UINT});
            for (const Node* definition : program.definitions) {
                registerDefinition(state, *definition);
            }
            for (const Node* global : program.globals) {
                variable(state, *global);
            }
            for (const Node* definition : program.definitions) {
                analyzeDefinition(state, *definition);
            }
            closeScope(state);
            if (!state.result.main || !state.validMain) {
                fail(state, 310, state.result.main ? state.result.main->children[1].position : 0);
            }
        }
    }

    Result analysis(const Tree::Program& program, LT::LexTable& lt, IT::IdTable& it) {
        Result result;
        result.outputTypes.resize(lt.size);
        result.ternaryPromotion.resize(lt.size);
        AnalysisState state{lt, it, result};
        run(state, program);
        result.resolution.reserve(lt.size);
        for (int i = 0; i < lt.size; ++i) {
            result.resolution.push_back(lt.table[i].idxTI);
        }
        return result;
    }
}
