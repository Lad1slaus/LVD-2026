#include "Polish.h"

#include <algorithm>
#include <sstream>

#include "Error.h"

namespace Polish {
    namespace {
        std::string itemText(const char code, int idxTI, IT::IdTable& idtable, bool labStyle) {
            std::ostringstream text;
            switch (code) {
            case LEX_ID:
                if (idxTI >= 0 && idxTI < idtable.size) {
                    const IT::Entry& entry = idtable.table[idxTI];
                    text << entry.id;
                    if (labStyle && entry.idtype == IT::F) {
                        text << " @" << entry.nparams;
                    }
                }
                else {
                    text << "<идент>";
                }
                break;
            case LEX_LITERAL:
                if (idxTI >= 0 && idxTI < idtable.size) {
                    const IT::Entry& entry = idtable.table[idxTI];
                    if (entry.iddatatype == IT::CHAR) {
                        text << entry.id;
                    }
                    else {
                        text << entry.value.vint;
                    }
                }
                break;
            case LEX_PLUSPLUS: text << "++"; break;
            case LEX_MINUSMINUS: text << "--"; break;
            case LEX_TILDE: text << "~"; break;
            case LEX_QUESTION: text << "?:"; break;
            case LEX_POLIZ_PLACEHOLDER: text << "#"; break;
            default: text << code; break;
            }
            return text.str();
        }

        void parseConditional(Converter& converter);

        char current(const Converter& converter) {
            if (converter.position < 0 || converter.position >= converter.lextable.size) {
                return '\0';
            }
            return converter.lextable.table[converter.position].lexema[0];
        }

        void expect(const Converter& converter, char code) {
            if (current(converter) != code) {
                throw Error::geterrorin(604, converter.position < converter.lextable.size ? converter.lextable.table[converter.position].sn : -1, -1);
            }
        }

        void emit(Converter& converter, char code, int idxTI) {
            const bool available = converter.position < converter.lextable.size;
            converter.output.push_back({ code, idxTI, available ? converter.lextable.table[converter.position].sn : -1,
                available ? converter.lextable.table[converter.position].col : -1 });
        }

        void parseArguments(Converter& converter) {
            parseConditional(converter);
            while (current(converter) == LEX_COMMA) {
                ++converter.position;
                parseConditional(converter);
            }
        }

        void parsePrimary(Converter& converter) {
            const char code = current(converter);
            if (code == LEX_LEFTHESIS) {
                ++converter.position;
                parseConditional(converter);
                expect(converter, LEX_RIGHTHESIS);
                ++converter.position;
                return;
            }
            if (code == LEX_ID) {
                const int identifierIndex = converter.lextable.table[converter.position].idxTI;
                ++converter.position;
                if (current(converter) == LEX_LEFTHESIS) {
                    ++converter.position;
                    if (current(converter) != LEX_RIGHTHESIS) {
                        parseArguments(converter);
                    }
                    expect(converter, LEX_RIGHTHESIS);
                    ++converter.position;
                    const LT::Entry& closing = converter.lextable.table[converter.position - 1];
                    converter.output.push_back(Item{ LEX_ID, identifierIndex, closing.sn, closing.col });
                    return;
                }
                emit(converter, LEX_ID, identifierIndex);
                return;
            }
            if (code == LEX_LITERAL) {
                emit(converter, LEX_LITERAL, converter.lextable.table[converter.position].idxTI);
                ++converter.position;
                return;
            }
            throw Error::geterrorin(604, converter.position < converter.lextable.size ? converter.lextable.table[converter.position].sn : -1, -1);
        }

        void parseUnary(Converter& converter) {
            const char code = current(converter);
            if (code == LEX_PLUSPLUS || code == LEX_MINUSMINUS) {
                const char operation = code;
                ++converter.position;
                expect(converter, LEX_ID);
                emit(converter, LEX_ID, converter.lextable.table[converter.position].idxTI);
                ++converter.position;
                emit(converter, operation, LT_TI_NULLIDX);
                return;
            }
            if (code == LEX_TILDE) {
                ++converter.position;
                parseUnary(converter);
                emit(converter, LEX_TILDE, LT_TI_NULLIDX);
                return;
            }
            parsePrimary(converter);
        }

        void parseConditional(Converter& converter) {
            parseUnary(converter);
            if (current(converter) == LEX_QUESTION) {
                const LT::Entry question = converter.lextable.table[converter.position];
                ++converter.position;
                parseConditional(converter);
                expect(converter, LEX_COLON);
                ++converter.position;
                parseConditional(converter);
                converter.output.push_back(Item{ LEX_QUESTION, LT_TI_NULLIDX, question.sn, question.col });
            }
        }
    }

    Converter create(LT::LexTable& lextable, IT::IdTable& idtable, std::string_view source) {
        return {lextable, idtable, source, std::vector<std::string>(lextable.size),
            std::vector<int>(lextable.size)};
    }

    bool converted(const Converter& converter, int start) {
        return start >= 0 && start < converter.lextable.size && converter.lengths[start] != 0;
    }

    int convert(Converter& converter, int start) {
        if (converted(converter, start)) {
            return converter.lengths[start];
        }

        converter.position = start;
        converter.output.clear();
        parseConditional(converter);

        const int consumed = converter.position - start;
        const int length = static_cast<int>(converter.output.size());
        if (length <= 0 || length > consumed) {
            throw Error::geterror(1);
        }

        if (!converter.source.empty()) {
            const size_t first = static_cast<size_t>(converter.lextable.table[start].sourceOffset);
            const size_t last = converter.position < converter.lextable.size
                ? static_cast<size_t>(converter.lextable.table[converter.position].sourceOffset) : converter.source.size();
            std::string expression(converter.source.substr(first, last - first));
            std::replace(expression.begin(), expression.end(), '\n', ' ');
            while (!expression.empty() && expression.back() == ' ') {
                expression.pop_back();
            }
            converter.originalExpressions[start] = std::move(expression);
        }

        for (int i = 0; i < length; ++i) {
            LT::Entry& entry = converter.lextable.table[start + i];
            entry.lexema[0] = converter.output[static_cast<size_t>(i)].code;
            entry.idxTI = converter.output[static_cast<size_t>(i)].idxTI;
            entry.sn = converter.output[static_cast<size_t>(i)].sn;
            entry.col = converter.output[static_cast<size_t>(i)].col;
        }
        for (int i = length; i < consumed; ++i) {
            LT::Entry& entry = converter.lextable.table[start + i];
            entry.lexema[0] = LEX_POLIZ_PLACEHOLDER;
            entry.idxTI = LT_TI_NULLIDX;
        }

        converter.lengths[start] = length;
        converter.conversionOrder.push_back(start);
        return length;
    }

    int length(const Converter& converter, int start) {
        return converted(converter, start) ? converter.lengths[start] : -1;
    }

    std::string text(const Converter& converter, int start, bool labStyle) {
        if (!converted(converter, start)) {
            return std::string();
        }

        std::ostringstream text;
        for (int i = 0; i < converter.lengths[start]; ++i) {
            if (i > 0) {
                text << ' ';
            }
            const LT::Entry& entry = converter.lextable.table[start + i];
            text << itemText(entry.lexema[0], entry.idxTI, converter.idtable, labStyle);
        }
        return text.str();
    }

    std::string originalText(const Converter& converter, int start) {
        return converted(converter, start) ? converter.originalExpressions[start] : std::string();
    }

    const std::vector<int>& order(const Converter& converter) {
        return converter.conversionOrder;
    }

    namespace {
        void convertExpressions(const Tree::Node& node, Converter& converter) {
            if (node.symbol == GRB::N('E')) {
                convert(converter, node.children.front().position);
                return;
            }
            if (node.symbol == GRB::N('A')) {
                const Tree::Node* argument = &node;
                while (argument != nullptr) {
                    convert(converter, argument->children.front().position);
                    const size_t comma = Tree::findLabel(*argument, LEX_COMMA);
                    argument = comma == argument->children.size() ? nullptr : &argument->children[comma + 1];
                }
                return;
            }
            for (const Tree::Node& child : node.children) {
                convertExpressions(child, converter);
            }
        }

        void convertChild(const Tree::Node& node, char nonterminal, Converter& converter) {
            for (const Tree::Node& child : node.children) {
                if (child.symbol == GRB::N(nonterminal)) {
                    convertExpressions(child, converter);
                    return;
                }
            }
        }
    }

    void convertProgram(const Tree::Program& program, const Tree::Node& main, Converter& converter) {
        for (const Tree::Node* definition : program.definitions) {
            if (definition != &main) {
                convertChild(*definition, 'B', converter);
            }
        }
        for (const Tree::Node* declaration : program.globals) {
            convertChild(*declaration, 'E', converter);
        }
        convertChild(main, 'B', converter);
    }

    bool PolishNotation(int start, LT::LexTable& lextable, IT::IdTable& idtable) {
        Converter converter = create(lextable, idtable);
        convert(converter, start);
        return converted(converter, start);
    }
}
