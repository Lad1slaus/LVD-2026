#include "MFST.h"

#include <algorithm>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <string>

namespace MFST
{
    namespace {
        std::ostream& tracePrefix(const Mfst& parser)
        {
            return std::cout << std::left << std::setw(4) << parser.traceStep << ": ";
        }

        void printTrace(const Mfst& parser, const std::string& rule = {})
        {
            std::string tape;
            std::string stackText;
            for (size_t i = static_cast<size_t>(parser.lenta_position); i < parser.lenta.size() && tape.size() < 25; ++i)
            {
                tape += GRB::alphabet_to_char(parser.lenta[i]);
            }
            size_t node = parser.top;
            for (; node != 0 && stackText.size() < 24; node = parser.stack[node].previous)
            {
                stackText += GRB::alphabet_to_char(parser.stack[node].symbol);
            }
            if (node != 0)
            {
                stackText += "...";
            }

            tracePrefix(parser) << std::setw(20) << rule << std::setw(30) << tape << stackText << '\n';
        }

        void push(Mfst& parser, GRBALPHABET symbol)
        {
            parser.stack.push_back({ symbol, parser.top });
            parser.top = parser.stack.size() - 1;
        }

        void savestate(Mfst& parser, short alternative)
        {
            parser.storestate.push_back({ parser.lenta_position, parser.top, parser.stack.size(), parser.productions.size(), alternative });
            tracePrefix(parser) << std::setw(20) << "SAVESTATE:" << parser.storestate.size() << '\n';
        }

        bool reststate(Mfst& parser)
        {
            if (parser.storestate.empty())
            {
                return false;
            }
            const MfstState state = parser.storestate.back();
            parser.storestate.pop_back();
            parser.lenta_position = state.position;
            parser.top = state.top;
            parser.stack.resize(state.stackSize);
            parser.productions.resize(state.productionCount);
            parser.nextChain = state.nextChain;
            tracePrefix(parser) << "RESTSTATE\n";
            printTrace(parser);
            return true;
        }

        const char* stepName(RC_STEP result)
        {
            switch (result)
            {
            case NS_NORULE: return "NS_NORULE";
            case NS_NORULECHAIN: return "NS_NORULECHAIN";
            case TS_NOK: return "TS_NOK";
            case NS_OK: return "NS_OK";
            case TS_OK: return "TS_OK";
            }
            return "";
        }

        bool isBracket(GRBALPHABET symbol)
        {
            return symbol == LEX_LEFTBRACE || symbol == LEX_RIGHTBRACE ||
                symbol == LEX_LEFTHESIS || symbol == LEX_RIGHTHESIS;
        }

        int diagnosisWeight(const MfstDiagnosis& candidate)
        {
            if (candidate.expected == LEX_SEMICOLON)
            {
                return 4;
            }
            if (candidate.expected == 0)
            {
                return 2;
            }
            return isBracket(candidate.expected) ? 1 : 3;
        }

        void savediagnosis(Mfst& parser, RC_STEP result)
        {
            const GRBALPHABET expected = result == TS_NOK ? parser.stack[parser.top].symbol : 0;
            const MfstDiagnosis current{ parser.lenta_position, result, parser.active, expected };
            auto index = parser.diagnosis.begin();
            while (index != parser.diagnosis.end() && index->position >= current.position)
            {
                if (index->position == current.position && index->step == current.step &&
                    index->production.rule == current.production.rule &&
                    index->production.chain == current.production.chain && index->expected == current.expected)
                {
                    return;
                }
                if (index->position == current.position && diagnosisWeight(*index) < diagnosisWeight(current))
                {
                    break;
                }
                ++index;
            }
            if (index != parser.diagnosis.end())
            {
                std::move_backward(index, parser.diagnosis.end() - 1, parser.diagnosis.end());
                *index = current;
            }
        }

        bool fail(Mfst& parser)
        {
            const MfstDiagnosis& best = parser.diagnosis.front();
            int errorId = 600;
            const bool atEnd = best.position == parser.lextable.size;
            const auto* rule = best.production.rule >= 0 ? &parser.grebach.rules[best.production.rule] : nullptr;
            const bool missingBody = atEnd && best.step == NS_NORULECHAIN &&
                rule && rule->nn == GRB::N('B');
            if (missingBody)
            {
                errorId = 605;
            }
            else if (best.expected == LEX_SEMICOLON)
            {
                errorId = 602;
            }
            else if (isBracket(best.expected))
            {
                errorId = 603;
            }
            else if (best.expected != parser.grebach.stbottomT && rule)
            {
                errorId = atEnd && rule->nn == GRB::N('R') ? 603 : rule->iderror;
                if (rule->nn == parser.grebach.startN && best.production.chain >= 0)
                {
                    const auto first = rule->chains[best.production.chain].front();
                    if (first == LEX_FUNCTION || first == LEX_PROCEDURE)
                    {
                        errorId = 605;
                    }
                }
            }

            int line = -1;
            int column = -1;
            if (parser.lextable.size > 0)
            {
                const LT::Entry& token = parser.lextable.table[(std::min)(best.position, parser.lextable.size - 1)];
                line = token.sn;
                column = token.col;
            }
            parser.lastError = Error::geterrorin(errorId, line, column);
            if (missingBody)
            {
                strcpy_s(parser.lastError.message, "После заголовка функции или процедуры ожидается тело в фигурных скобках { ... }");
            }
            return false;
        }

        Tree::Node buildNode(const Mfst& parser, GRBALPHABET symbol, size_t& productionIndex, int& tokenIndex)
        {
            Tree::Node node;
            node.symbol = symbol;
            if (GRB::isT(symbol))
            {
                node.position = tokenIndex++;
                return node;
            }

            const Production production = parser.productions[productionIndex++];
            node.rule = production.rule;
            node.chain = production.chain;
            const auto& chain = parser.grebach.rules[node.rule].chains[node.chain];
            node.children.reserve(chain.size());
            for (GRBALPHABET child : chain)
            {
                node.children.push_back(buildNode(parser, child, productionIndex, tokenIndex));
            }
            return node;
        }

        RC_STEP step(Mfst& parser)
        {
            const GRBALPHABET symbol = parser.stack[parser.top].symbol;
            const GRBALPHABET terminal = parser.lenta[parser.lenta_position];
            ++parser.traceStep;
            if (GRB::isT(symbol))
            {
                if (symbol != terminal)
                {
                    return TS_NOK;
                }
                parser.top = parser.stack[parser.top].previous;
                ++parser.lenta_position;
                printTrace(parser);
                return TS_OK;
            }

            parser.active = { GRB::getRule(parser.grebach, symbol), -1 };
            if (parser.active.rule < 0)
            {
                return NS_NORULE;
            }
            const GRB::Rule& rule = parser.grebach.rules[parser.active.rule];
            parser.active.chain = GRB::getNextChain(rule, terminal, parser.nextChain);
            parser.nextChain = 0;
            if (parser.active.chain < 0)
            {
                return NS_NORULECHAIN;
            }

            printTrace(parser, GRB::getCRule(rule, parser.active.chain));
            const short alternative = GRB::getNextChain(rule, terminal, static_cast<short>(parser.active.chain + 1));
            if (alternative >= 0)
            {
                savestate(parser, alternative);
            }
            parser.top = parser.stack[parser.top].previous;
            const auto& chain = rule.chains[parser.active.chain];
            for (size_t i = chain.size(); i > 0; --i)
            {
                push(parser, chain[i - 1]);
            }
            parser.productions.push_back(parser.active);
            printTrace(parser);
            return NS_OK;
        }
    }

    Mfst create(LEX::LEX lexicalResult, const GRB::Greibach& grammar)
    {
        Mfst parser{grammar, lexicalResult.lextable};
        if (parser.lextable.size < 0 || parser.lextable.size > LT_MAXSIZE)
        {
            throw Error::geterror(125);
        }
        if ((parser.lextable.size > 0 && parser.lextable.table == nullptr) ||
            (lexicalResult.idtable.size > 0 && lexicalResult.idtable.table == nullptr))
        {
            throw Error::geterror(0);
        }

        parser.lenta.reserve(static_cast<size_t>(parser.lextable.size) + 1);
        for (int i = 0; i < parser.lextable.size; ++i)
        {
            parser.lenta.push_back(GRB::T(parser.lextable.table[i].lexema[0]));
        }
        parser.lenta.push_back(parser.grebach.stbottomT);
        push(parser, parser.grebach.stbottomT);
        push(parser, parser.grebach.startN);
        return parser;
    }

    bool start(Mfst& parser)
    {
        std::cout << "Шаг : Правило             Входная лента                 Стек\n";

        constexpr int maxSteps = 4000000;
        for (int number = 0; number < maxSteps; ++number)
        {
            if (parser.stack[parser.top].symbol == parser.grebach.stbottomT && parser.lenta_position == parser.lextable.size)
            {
                size_t productionIndex = 0;
                int tokenIndex = 0;
                parser.tree = buildNode(parser, parser.grebach.startN, productionIndex, tokenIndex);
                std::cout << "\nВходная цепочка разобрана без ошибок\n";
                return true;
            }

            const RC_STEP result = step(parser);
            if (result == NS_OK || result == TS_OK)
            {
                continue;
            }
            savediagnosis(parser, result);
            tracePrefix(parser) << (result == TS_NOK ? "TS_NOK/NS_NORULECHAIN"
                : result == NS_NORULECHAIN ? "TNS_NORULECHAIN/NS_NORULE" : stepName(result)) << '\n';
            if (!reststate(parser))
            {
                return fail(parser);
            }
        }

        std::cout << "\nПревышен лимит шагов разбора\n";
        throw Error::geterror(119);
    }

    void printDiagnosis(const Mfst& parser)
    {
        std::cout << "\nСинтаксический анализ завершился с ошибкой\n";
        for (size_t i = 0; i < parser.diagnosis.size() && parser.diagnosis[i].position >= 0; ++i)
        {
            const MfstDiagnosis& candidate = parser.diagnosis[i];
            std::cout << "  диагностика " << (i + 1) << ": " << stepName(candidate.step);
            if (candidate.expected != 0)
            {
                std::cout << " (ожидался '" << GRB::alphabet_to_char(candidate.expected) << "')";
            }
            std::cout << " (позиция " << candidate.position << ")\n";
        }
    }
}
