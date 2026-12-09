#include "In.h"
#include "Error.h"
#include "InTable.h"

#include <fstream>
#include <iterator>
#include <memory>
#include <string>

namespace In {
    namespace {
        const int DEFAULT_CODE[256] = IN_CODE_TABLE;

        size_t utf8Width(const std::string& source, size_t start) {
            const unsigned char first = static_cast<unsigned char>(source[start]);
            if (first < 0x80) {
                return 1;
            }
            if (first < 0xC2 || first > 0xF4) {
                return 0;
            }

            const size_t width = first < 0xE0 ? 2 : first < 0xF0 ? 3 : 4;
            if (width > source.size() - start) {
                return 0;
            }
            const unsigned char second = static_cast<unsigned char>(source[start + 1]);
            if ((first == 0xE0 && second < 0xA0) || (first == 0xED && second >= 0xA0) ||
                (first == 0xF0 && second < 0x90) || (first == 0xF4 && second >= 0x90))
            {
                return 0;
            }
            for (size_t index = 1; index < width; ++index) {
                if ((static_cast<unsigned char>(source[start + index]) & 0xC0) != 0x80) {
                    return 0;
                }
            }
            return width;
        }
    }

    IN getin(wchar_t infile[]) {
        IN result = {};
        for (int i = 0; i < 256; ++i) {
            result.code[i] = DEFAULT_CODE[i];
        }

        std::ifstream file(infile, std::ios::binary);
        if (!file.is_open()) {
            throw Error::geterror(110);
        }

        file.seekg(0, std::ios::end);
        const std::streamoff fileSize = file.tellg();
        file.seekg(0, std::ios::beg);
        if (fileSize >= static_cast<std::streamoff>(IN_MAX_LEN_TEXT)) {
            file.close();
            throw Error::geterror(106);
        }

        const std::string source((std::istreambuf_iterator<char>(file)),
            std::istreambuf_iterator<char>());
        if (file.bad()) {
            throw Error::geterror(110);
        }
        file.close();

        if (source.size() >= static_cast<size_t>(IN_MAX_LEN_TEXT)) {
            throw Error::geterror(106);
        }

        const bool hasBom = source.size() >= 3 && static_cast<unsigned char>(source[0]) == 0xEF &&
            static_cast<unsigned char>(source[1]) == 0xBB && static_cast<unsigned char>(source[2]) == 0xBF;
        const size_t start = hasBom ? 3 : 0;
        size_t validUtf8Until = start;
        while (validUtf8Until < source.size()) {
            const size_t width = utf8Width(source, validUtf8Until);
            if (width == 0) {
                break;
            }
            validUtf8Until += width;
        }
        const bool isUtf8 = hasBom || validUtf8Until == source.size();

        std::unique_ptr<char[]> text(new char[IN_MAX_LEN_TEXT]);
        std::unique_ptr<int[]> sourceColumns(new int[IN_MAX_LEN_TEXT]());

        int position = 0;
        int line = 0;
        int column = 0;
        bool insideLiteral = false;
        bool lineHasContent = false;
        bool previousWasSpace = false;

        const auto trimTrailingSpaces = [&]() {
            if (!insideLiteral) {
                while (position > 0 && text[position - 1] == ' ') {
                    --position;
                    ++result.ignor;
                }
            }
        };

        const auto finishLine = [&]() {
            trimTrailingSpaces();
            if (position >= IN_MAX_LEN_TEXT - 1) {
                throw Error::geterror(114);
            }
            sourceColumns[position] = column;
            text[position++] = IN_CODE_ENDL;
            ++result.lines;
            ++line;
            column = 0;
            lineHasContent = false;
            previousWasSpace = false;
        };

        enum State { Normal, LineComment, BlockComment };

        State state = State::Normal;
        int commentLine = 0;
        int commentColumn = 0;

        for (size_t index = start; index < source.size(); ++index) {
            if (hasBom && index == validUtf8Until) {
                throw Error::geterrorin(111, line, column);
            }
            unsigned char original = static_cast<unsigned char>(source[index]);
            if (!insideLiteral && original == '\r' &&
                (index + 1 == source.size() || source[index + 1] != '\n'))
            {
                original = IN_CODE_ENDL;
            }
            if (isUtf8 && state != State::Normal && (original & 0xC0) == 0x80) {
                continue;
            }

            if (state != State::Normal) {
                if (state == State::BlockComment && original == '*' &&
                    index + 1 < source.size() && source[index + 1] == '/')
                {
                    ++index;
                    column += 2;
                    state = State::Normal;
                }
                else if (original == IN_CODE_ENDL) {
                    finishLine();
                    if (state == State::LineComment) {
                        state = State::Normal;
                    }
                }
                else {
                    ++column;
                }
                continue;
            }

            if (!insideLiteral && original == '/') {
                const bool hasNext = index + 1 < source.size();
                const char next = hasNext ? source[index + 1] : '\0';
                if (hasNext && (next == '/' || next == '*')) {
                    if (lineHasContent && !previousWasSpace) {
                        if (position >= IN_MAX_LEN_TEXT - 1) {
                            throw Error::geterror(114);
                        }
                        sourceColumns[position] = column;
                        text[position++] = ' ';
                        previousWasSpace = true;
                    }
                    commentLine = line;
                    commentColumn = column;
                    ++index;
                    column += 2;
                    state = next == '/' ? State::LineComment : State::BlockComment;
                    continue;
                }
            }

            if (!insideLiteral && original == '\'' && source.size() - index >= 3 &&
                source[index + 2] == '\'' && static_cast<unsigned char>(source[index + 1]) <= 127)
            {
                if (position > IN_MAX_LEN_TEXT - 4) {
                    throw Error::geterror(114);
                }
                for (int offset = 0; offset < 3; ++offset) {
                    const char byte = source[index + offset];
                    sourceColumns[position] = column;
                    text[position++] = byte;
                    if (byte == IN_CODE_ENDL) {
                        ++result.lines;
                        ++line;
                        column = 0;
                    }
                    else {
                        ++column;
                    }
                }
                index += 2;
                lineHasContent = true;
                previousWasSpace = false;
                continue;
            }

            unsigned char symbol = original;
            const int code = insideLiteral ? IN::T : result.code[original];

            if (code == IN::F) {
                throw Error::geterrorin(111, line, column);
            }

            if (code == IN::I) {
                ++result.ignor;
                ++column;
                continue;
            }

            if (code >= 0 && code <= 255) {
                symbol = static_cast<unsigned char>(code);
                ++result.ignor;
            }

            if (symbol == IN_CODE_ENDL) {
                finishLine();
                continue;
            }

            if (!insideLiteral && symbol == ' ') {
                if (!lineHasContent || previousWasSpace) {
                    ++result.ignor;
                    ++column;
                    continue;
                }
                previousWasSpace = true;
            }
            else {
                previousWasSpace = false;
            }

            if (position >= IN_MAX_LEN_TEXT - 1) {
                throw Error::geterror(114);
            }

            sourceColumns[position] = column;
            text[position++] = static_cast<char>(symbol);
            if (symbol == '\'') {
                insideLiteral = !insideLiteral;
            }
            if (symbol != ' ' || insideLiteral) {
                lineHasContent = true;
            }
            ++column;
        }

        if (state == State::BlockComment) {
            throw Error::geterrorin(128, commentLine, commentColumn);
        }

        trimTrailingSpaces();

        text[position] = '\0';
        result.size = position;
        result.lines = position == 0
            ? 0
            : result.lines + (text[position - 1] == IN_CODE_ENDL ? 0 : 1);
        result.text = text.release();
        result.sourceColumns = sourceColumns.release();
        return result;
    }
}
