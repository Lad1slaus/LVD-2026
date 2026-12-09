#include "Lex.h"
#include "Error.h"
#include "FST.h"

#include <cstring>
#include <string>

namespace Lexer {
    namespace {
        const unsigned long long UINT_MAX_VALUE = 4294967295ULL;
        const int IDENTIFIER_MAX_LENGTH = 64;

        bool isAsciiLetter(char c) {
            return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        }

        bool isDigit(char c) {
            return c >= '0' && c <= '9';
        }

        bool isHexDigit(char c) {
            return isDigit(c) || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
        }

        bool isIdentifierStart(char c) {
            return isAsciiLetter(c) || c == '_';
        }

        bool isIdentifierChar(char c) {
            return isIdentifierStart(c) || isDigit(c);
        }

        FST::NODE transitions(bool (*accept)(char), short destination) {
            FST::NODE state;
            for (char c = '0'; c <= 'z'; ++c) {
                if (accept(c)) {
                    state.push_back({ c, destination });
                }
            }
            return state;
        }

        bool matchIdentifier(const char* text) {
            static const std::vector<FST::NODE> nodes = {
                transitions(isIdentifierStart, 1), transitions(isIdentifierChar, 1)
            };
            return FST::execute(text, nodes);
        }

        bool matchExact(std::string_view text, std::string_view pattern) {
            if (text.size() != pattern.size()) {
                return false;
            }
            std::vector<FST::NODE> nodes(pattern.size() + 1);
            for (size_t i = 0; i < pattern.size(); ++i) {
                nodes[i].push_back({ pattern[i], static_cast<short>(i + 1) });
            }
            return FST::execute(text, nodes);
        }

        bool matchDecimal(const char* text) {
            static const FST::NODE digits = transitions(isDigit, 1);
            static const std::vector<FST::NODE> nodes = { digits, digits };
            return FST::execute(text, nodes);
        }

        bool matchHexadecimal(const char* text) {
            static const FST::NODE digits = transitions(isHexDigit, 3);
            static const std::vector<FST::NODE> nodes = {
                {{ '0', 1 }}, {{ 'x', 2 }, { 'X', 2 }}, digits, digits
            };
            return FST::execute(text, nodes);
        }

        struct Scanner {
            const In::IN& in;
            LT::LexTable& lextable;
            IT::IdTable& idtable;
            int position = 0;
            int line = 0;
        };

        char at(const Scanner& scanner, int index) {
            if (index < 0 || index >= scanner.in.size) {
                return '\0';
            }
            return scanner.in.text[index];
        }

        int columnAt(const Scanner& scanner, int index) {
            if (scanner.in.sourceColumns != nullptr && index >= 0 && index < scanner.in.size) {
                return scanner.in.sourceColumns[index];
            }
            return 0;
        }

        bool expectsDeclarationName(const Scanner& scanner) {
            const int last = scanner.lextable.size - 1;
            if (last < 0) {
                return false;
            }
            const char token = scanner.lextable.table[last].lexema[0];
            return token == LEX_FUNCTION || token == LEX_PROCEDURE ||
                ((token == LEX_UINT || token == LEX_CHAR) &&
                    (last == 0 || scanner.lextable.table[last - 1].lexema[0] != LEX_COLON));
        }

        void advance(Scanner& scanner) {
            if (scanner.position < scanner.in.size && scanner.in.text[scanner.position] == '\n') {
                ++scanner.line;
            }
            ++scanner.position;
        }

        void addLexeme(Scanner& scanner, char code, int identifierIndex, int start, int startLine) {
            LT::Entry entry = {};
            entry.lexema[0] = code;
            entry.sn = startLine;
            entry.idxTI = identifierIndex;
            entry.col = columnAt(scanner, start);
            entry.sourceOffset = start;
            LT::Add(scanner.lextable, entry);
        }

        void addLexeme(Scanner& scanner, char code, int identifierIndex = LT_TI_NULLIDX) {
            addLexeme(scanner, code, identifierIndex, scanner.position, scanner.line);
        }

        int internIdentifier(Scanner& scanner, const std::string& name) {
            const int found = IT::IsId(scanner.idtable, name.c_str());
            if (found != TI_NULLIDX) {
                return found;
            }

            IT::Entry entry = {};
            entry.idxfirstLE = scanner.lextable.size;
            strncpy_s(entry.id, name.c_str(), ID_MAXSIZE - 1);
            entry.iddatatype = IT::NONE;
            entry.idtype = IT::V;
            entry.value.vint = 0;
            entry.scope = 0;
            entry.idxDefinition = LT_TI_NULLIDX;
            entry.idxfirstParam = TI_NULLIDX;
            entry.nparams = 0;
            entry.used = false;
            IT::Add(scanner.idtable, entry);
            return scanner.idtable.size - 1;
        }

        int addIntegerLiteral(Scanner& scanner, unsigned int value, const std::string& text) {
            IT::Entry entry = {};
            entry.idxfirstLE = scanner.lextable.size;
            strncpy_s(entry.id, text.c_str(), ID_MAXSIZE - 1);
            entry.iddatatype = IT::UINT;
            entry.idtype = IT::L;
            entry.value.vint = value;
            entry.scope = 0;
            entry.idxDefinition = LT_TI_NULLIDX;
            entry.idxfirstParam = TI_NULLIDX;
            entry.nparams = 0;
            entry.used = true;
            IT::Add(scanner.idtable, entry);
            return scanner.idtable.size - 1;
        }

        int addCharacterLiteral(Scanner& scanner, unsigned char value) {
            IT::Entry entry = {};
            entry.idxfirstLE = scanner.lextable.size;
            const std::string text = value < 32 || value == 127
                ? "ASCII(" + std::to_string(value) + ")"
                : std::string("'") + static_cast<char>(value) + "'";
            strncpy_s(entry.id, text.c_str(), ID_MAXSIZE - 1);
            entry.iddatatype = IT::CHAR;
            entry.idtype = IT::L;
            entry.value.vint = 0;
            entry.value.vchar = value;
            entry.scope = 0;
            entry.idxDefinition = LT_TI_NULLIDX;
            entry.idxfirstParam = TI_NULLIDX;
            entry.nparams = 0;
            entry.used = true;
            IT::Add(scanner.idtable, entry);
            return scanner.idtable.size - 1;
        }

        void skipSpace(Scanner& scanner) {
            while (scanner.position < scanner.in.size && (scanner.in.text[scanner.position] == ' ' || scanner.in.text[scanner.position] == '\n')) {
                advance(scanner);
            }
        }

        void readIdentifierOrKeyword(Scanner& scanner) {
            const int start = scanner.position;
            const int startLine = scanner.line;
            const int startColumn = columnAt(scanner, scanner.position);

            while (scanner.position < scanner.in.size && isIdentifierChar(scanner.in.text[scanner.position])) {
                advance(scanner);
            }

            const int length = scanner.position - start;
            if (length > IDENTIFIER_MAX_LENGTH) {
                throw Error::geterrorin(127, startLine, startColumn);
            }

            const std::string text(scanner.in.text + start, static_cast<size_t>(length));
            if (!matchIdentifier(text.c_str())) {
                throw Error::geterrorin(122, startLine, startColumn);
            }

            struct Keyword {
                const char* text;
                char code;
            };
            static const Keyword keywords[] =
            {
                { "unsigned",  LEX_UINT },
                { "int",       LEX_UINT },
                { "char",      LEX_CHAR },
                { "function",  LEX_FUNCTION },
                { "procedure", LEX_PROCEDURE },
                { "return",    LEX_RETURN },
                { "if",        LEX_IF },
                { "else",      LEX_ELSE },
                { "input",     LEX_INPUT },
                { "output",    LEX_OUTPUT }
            };

            for (const Keyword& keyword : keywords) {
                if (text != keyword.text) {
                    continue;
                }
                if (expectsDeclarationName(scanner)) {
                    throw Error::geterrorin(131, startLine, startColumn);
                }
                if (text == "int") {
                    throw Error::geterrorin(122, startLine, startColumn);
                }
                if (text == "unsigned") {
                    skipSpace(scanner);
                    const int typeLine = scanner.line;
                    const int typeColumn = columnAt(scanner, scanner.position);
                    const int typeStart = scanner.position;
                    while (scanner.position < scanner.in.size && isIdentifierChar(scanner.in.text[scanner.position])) {
                        advance(scanner);
                    }
                    const std::string second(scanner.in.text + typeStart, static_cast<size_t>(scanner.position - typeStart));
                    if (second != "int") {
                        throw Error::geterrorin(122, typeLine, typeColumn);
                    }
                }
                addLexeme(scanner, keyword.code, LT_TI_NULLIDX, start, startLine);
                return;
            }

            const int identifierIndex = internIdentifier(scanner, text);
            addLexeme(scanner, LEX_ID, identifierIndex, start, startLine);
        }

        void readNumber(Scanner& scanner) {
            const int start = scanner.position;
            const int startLine = scanner.line;
            const int startColumn = columnAt(scanner, scanner.position);
            if (expectsDeclarationName(scanner)) {
                throw Error::geterrorin(130, startLine, startColumn);
            }

            bool hexadecimal = false;
            if (scanner.in.text[scanner.position] == '0' && (at(scanner, scanner.position + 1) == 'x' || at(scanner, scanner.position + 1) == 'X')) {
                hexadecimal = true;
                advance(scanner);
                advance(scanner);
                if (!isHexDigit(at(scanner, scanner.position))) {
                    throw Error::geterrorin(123, startLine, startColumn);
                }
                while (scanner.position < scanner.in.size && isHexDigit(scanner.in.text[scanner.position])) {
                    advance(scanner);
                }
            }
            else {
                while (scanner.position < scanner.in.size && isDigit(scanner.in.text[scanner.position])) {
                    advance(scanner);
                }
            }

            if (isIdentifierChar(at(scanner, scanner.position))) {
                throw Error::geterrorin(123, startLine, startColumn);
            }

            const std::string text(scanner.in.text + start, static_cast<size_t>(scanner.position - start));
            const bool valid = hexadecimal ? matchHexadecimal(text.c_str()) : matchDecimal(text.c_str());
            if (!valid) {
                throw Error::geterrorin(123, startLine, startColumn);
            }

            unsigned long long value = 0;
            const size_t digitsStart = hexadecimal ? 2 : 0;
            for (size_t i = digitsStart; i < text.size(); ++i) {
                const char digit = text[i];
                unsigned int digitValue = 0;
                if (digit >= '0' && digit <= '9') {
                    digitValue = static_cast<unsigned int>(digit - '0');
                }
                else if (digit >= 'A' && digit <= 'F') {
                    digitValue = static_cast<unsigned int>(digit - 'A') + 10;
                }
                else {
                    digitValue = static_cast<unsigned int>(digit - 'a') + 10;
                }

                const unsigned long long base = hexadecimal ? 16ULL : 10ULL;
                value = value * base + digitValue;
                if (value > UINT_MAX_VALUE) {
                    throw Error::geterrorin(124, startLine, startColumn);
                }
            }

            const int literalIndex = addIntegerLiteral(scanner, static_cast<unsigned int>(value), text);
            addLexeme(scanner, LEX_LITERAL, literalIndex, start, startLine);
        }

        void readCharacterLiteral(Scanner& scanner) {
            const int start = scanner.position;
            const int startLine = scanner.line;
            const int startColumn = columnAt(scanner, scanner.position);

            advance(scanner);

            if (scanner.position >= scanner.in.size) {
                throw Error::geterrorin(126, startLine, startColumn);
            }

            const unsigned char content = static_cast<unsigned char>(scanner.in.text[scanner.position]);
            if (content > 127) {
                throw Error::geterrorin(129, startLine, startColumn);
            }
            if (at(scanner, scanner.position + 1) != '\'') {
                throw Error::geterrorin(126, startLine, startColumn);
            }
            advance(scanner);
            advance(scanner);

            const int literalIndex = addCharacterLiteral(scanner, content);
            addLexeme(scanner, LEX_LITERAL, literalIndex, start, startLine);
        }

        void run(Scanner& scanner) {
            while (scanner.position < scanner.in.size) {
                const char current = scanner.in.text[scanner.position];

                if (current == ' ' || current == '\n') {
                    advance(scanner);
                    continue;
                }

                if (current == '/' || current == '*') {
                    throw Error::geterrorin(120, scanner.line, columnAt(scanner, scanner.position));
                }

                if (current == '\'') {
                    readCharacterLiteral(scanner);
                    continue;
                }

                if (isDigit(current)) {
                    readNumber(scanner);
                    continue;
                }

                if (isIdentifierStart(current)) {
                    readIdentifierOrKeyword(scanner);
                    continue;
                }

                const int column = columnAt(scanner, scanner.position);
                switch (current) {
                case '+':
                case '-':
                    if (at(scanner, scanner.position + 1) != current) {
                        throw Error::geterrorin(121, scanner.line, column);
                    }
                    addLexeme(scanner, current == '+' ? LEX_PLUSPLUS : LEX_MINUSMINUS);
                    advance(scanner);
                    advance(scanner);
                    break;
                case '~': case '?': case '=': case '(': case ')':
                case '{': case '}': case ',': case ';': case ':':
                    addLexeme(scanner, current);
                    advance(scanner);
                    break;
                default:
                    throw Error::geterrorin(120, scanner.line, column);
                }
            }
        }
    }

    void lexicalAnalysis(const In::IN& in, LT::LexTable& lextable, IT::IdTable& idtable) {
        if (in.text == nullptr || lextable.table == nullptr || idtable.table == nullptr) {
            throw Error::geterror(0);
        }

        Scanner scanner{in, lextable, idtable};
        run(scanner);
    }
}
