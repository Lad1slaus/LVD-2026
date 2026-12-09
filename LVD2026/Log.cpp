#include "Log.h"

#include <windows.h>

#undef IN
#undef OUT
#undef ERROR

#include <cstdio>
#include <cstring>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace Log {
    namespace {
        bool ready(LOG log) {
            return log.isOpen && log.stream != nullptr && log.stream->is_open();
        }

        void putLine(LOG log, const std::string& line) {
            if (!ready(log)) {
                return;
            }
            *log.stream << line << '\n';
            log.stream->flush();
        }
    }

    std::string cp1251ToUtf8(const char* data, int size) {
        if (data == nullptr || size <= 0) {
            return std::string();
        }

        int wideLength = MultiByteToWideChar(1251, 0, data, size, nullptr, 0);
        if (wideLength <= 0) {
            return std::string(data, static_cast<size_t>(size));
        }

        std::wstring wide(static_cast<size_t>(wideLength), L'\0');
        MultiByteToWideChar(1251, 0, data, size, wide.data(), wideLength);

        int utf8Length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideLength, nullptr, 0, nullptr, nullptr);
        if (utf8Length <= 0) {
            return std::string(data, static_cast<size_t>(size));
        }

        std::string utf8(static_cast<size_t>(utf8Length), '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideLength, utf8.data(), utf8Length, nullptr, nullptr);
        return utf8;
    }

    void setupConsole() {
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
    }

    LOG getlog(wchar_t logfile[]) {
        LOG log;
        wcscpy_s(log.logfile, PARM_MAX_SIZE, logfile);
        log.stream = new std::ofstream(logfile, std::ios::out | std::ios::trunc);
        if (!log.stream->is_open()) {
            delete log.stream;
            log.stream = nullptr;
            log.isOpen = false;
            throw Error::geterror(112);
        }
        log.isOpen = true;
        return log;
    }

    void WriteLine(LOG log, const char* text) {
        if (!ready(log) || text == nullptr) {
            return;
        }
        putLine(log, text);
    }

    void WriteLog(LOG log) {
        if (!ready(log)) {
            return;
        }

        time_t now = time(nullptr);
        struct tm timeinfo;
        localtime_s(&timeinfo, &now);
        char datebuf[80];
        strftime(datebuf, sizeof(datebuf), "%d.%m.%Y %H:%M:%S", &timeinfo);

        putLine(log, "==== Протокол работы транслятора языка LVD-2026 ====");
        putLine(log, std::string("Дата и время создания: ") + datebuf);
        putLine(log, std::string("Версия компилятора: 1.0"));
        putLine(log, "");
    }

    void WriteParm(LOG log, Parm::PARM parm) {
        if (!ready(log)) {
            return;
        }

        const auto writePath = [&](const char* label, const wchar_t* path) {
            char buffer[PARM_MAX_SIZE * 4] = {};
            size_t converted = 0;
            if (wcstombs_s(&converted, buffer, sizeof(buffer), path, _TRUNCATE) != 0) {
                strcpy_s(buffer, "[ошибка преобразования]");
            }
            putLine(log, std::string(label) + buffer);
        };

        putLine(log, "---- Входные параметры ----");
        writePath("-in:  ", parm.in);
        writePath("-out: ", parm.out);
        writePath("-log: ", parm.log);
        putLine(log, "");
    }

    void WriteIn(LOG log, In::IN in) {
        if (!ready(log)) {
            return;
        }

        putLine(log, "---- Результаты ввода исходного кода ----");

        char buffer[128];
        sprintf_s(buffer, "%-34s%d", "Количество строк:", in.lines);
        putLine(log, buffer);
        sprintf_s(buffer, "%-34s%d", "Количество символов:", in.size);
        putLine(log, buffer);
        sprintf_s(buffer, "%-34s%d", "Пропущено или заменено символов:", in.ignor);
        putLine(log, buffer);
        putLine(log, "");
    }

    void WriteSourceText(LOG log, const char* text, int size) {
        if (!ready(log) || text == nullptr || size <= 0) {
            return;
        }

        std::string converted = cp1251ToUtf8(text, size);
        putLine(log, converted);
    }

    void WriteSource(LOG log, In::IN in) {
        if (!ready(log)) {
            return;
        }

        putLine(log, "---- Преобразованный текст исходного кода ----");
        WriteSourceText(log, in.text, in.size);
        putLine(log, "");
    }

    void WriteDiagnostic(LOG log, Error::ERROR error) {
        if (!ready(log)) {
            return;
        }

        putLine(log, Error::format(error));
    }

    std::string lexemename(char code) {
        switch (code) {
        case LEX_UINT: return "unsigned int";
        case LEX_CHAR: return "char";
        case LEX_FUNCTION: return "function";
        case LEX_PROCEDURE: return "procedure";
        case LEX_RETURN: return "return";
        case LEX_IF: return "if";
        case LEX_ELSE: return "else";
        case LEX_INPUT: return "input";
        case LEX_OUTPUT: return "output";
        case LEX_ID: return "<идент>";
        case LEX_LITERAL: return "<литер>";
        case LEX_SEMICOLON: return ";";
        case LEX_COMMA: return ",";
        case LEX_LEFTBRACE: return "{";
        case LEX_RIGHTBRACE: return "}";
        case LEX_LEFTHESIS: return "(";
        case LEX_RIGHTHESIS: return ")";
        case LEX_COLON: return ":";
        case LEX_QUESTION: return "?";
        case LEX_ASSIGN: return "=";
        case LEX_PLUSPLUS: return "++";
        case LEX_MINUSMINUS: return "--";
        case LEX_TILDE: return "~";
        case LEX_POLIZ_PLACEHOLDER: return "#";
        default: return "?";
        }
    }

    std::string lexemetext(const LT::Entry& entry, IT::IdTable& idtable) {
        if (entry.idxTI == LT_TI_NULLIDX || entry.idxTI < 0 || entry.idxTI >= idtable.size) {
            return std::string();
        }

        const IT::Entry& id = idtable.table[entry.idxTI];
        return id.idtype == IT::L && id.iddatatype != IT::CHAR
            ? std::to_string(id.value.vint) : std::string(id.id);
    }

    void WriteLexTable(LOG log, LT::LexTable& lextable, IT::IdTable& idtable) {
        if (!ready(log)) {
            return;
        }

        putLine(log, "---- Таблица лексем ----");
        if (lextable.size == 0) {
            putLine(log, "");
            return;
        }

        putLine(log, "Представление по строкам исходного текста:");
        int index = 0;
        const int lastLine = lextable.table[lextable.size - 1].sn;
        for (int line = 0; line <= lastLine; ++line) {
            std::string codes;
            std::string texts;
            while (index < lextable.size && lextable.table[index].sn == line) {
                const LT::Entry& token = lextable.table[index++];
                codes += token.lexema[0];
                const std::string text = lexemetext(token, idtable);
                texts += text.empty() ? std::string(1, token.lexema[0]) : text;
                texts += ' ';
            }
            char prefix[16];
            sprintf_s(prefix, "%02d ", line + 1);
            putLine(log, std::string(prefix) + codes);
            putLine(log, std::string("   ") + texts);
        }

        putLine(log, "");
        putLine(log, " Подробная таблица лексем:");
        putLine(log, "  N  | код | лексема        | sn | idxTI");
        putLine(log, " ----+-----+----------------+----+------");
        for (int i = 0; i < lextable.size; ++i) {
            const LT::Entry& entry = lextable.table[i];
            std::ostringstream row;
            char number[16];
            sprintf_s(number, "%4d", i);
            row << number << " |  " << entry.lexema[0] << "  | "
                << std::setw(14) << std::left << lexemename(entry.lexema[0]) << " | "
                << std::setw(2) << (entry.sn + 1) << " | ";

            if (entry.idxTI == LT_TI_NULLIDX) {
                row << "-";
            }
            else {
                row << entry.idxTI << " (" << lexemetext(entry, idtable) << ")";
            }
            putLine(log, row.str());
        }
        putLine(log, "");
    }

    void WriteIdTable(LOG log, IT::IdTable& idtable) {
        if (!ready(log)) {
            return;
        }

        putLine(log, "---- Таблица идентификаторов ----");
        putLine(log, " LE | ID                             | тип   | вид | обл | параметры | значение");
        putLine(log, "----+--------------------------------+-------+-----+-----+-----------+---------");

        for (int i = 0; i < idtable.size; ++i) {
            const IT::Entry& entry = idtable.table[i];

            const char* dataType = entry.iddatatype == IT::UINT ? "uint" :
                entry.iddatatype == IT::CHAR ? "char" : "-";
            const char* kind = "-";
            switch (entry.idtype) {
            case IT::V: kind = "var"; break;
            case IT::F: kind = "func"; break;
            case IT::P: kind = "proc"; break;
            case IT::L: kind = "lit"; break;
            case IT::PA: kind = "parm"; break;
            default: break;
            }

            std::string value = "-";
            if (entry.idtype == IT::L) {
                value = entry.iddatatype == IT::CHAR ? std::string(entry.id) : std::to_string(entry.value.vint);
            }

            std::ostringstream row;
            char number[16];
            sprintf_s(number, "%3d", i);
            char name[ID_MAXSIZE + 1] = {};
            strcpy_s(name, entry.id);
            row << number << " | " << std::setw(30) << std::left << name << " | "
                << std::setw(5) << dataType << " | "
                << std::setw(4) << kind << " | "
                << std::setw(3) << entry.scope << " | "
                << std::setw(9);

            if (entry.idtype == IT::F || entry.idtype == IT::P) {
                std::ostringstream params;
                params << entry.nparams << " пар.";
                row << params.str();
            }
            else {
                row << "-";
            }

            row << " | " << value;
            putLine(log, row.str());
        }
        putLine(log, "");
    }

    void Close(LOG log) {
        if (log.isOpen && log.stream != nullptr) {
            if (log.stream->is_open()) {
                log.stream->flush();
                log.stream->close();
            }
            delete log.stream;
            log.stream = nullptr;
            log.isOpen = false;
        }
    }
}
