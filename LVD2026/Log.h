#pragma once
#include <fstream>
#include <string>

#include "In.h"
#include "Parm.h"
#include "Error.h"
#include "LT.h"
#include "IT.h"

namespace Log {
    struct LOG {
        wchar_t logfile[PARM_MAX_SIZE];
        std::ofstream* stream;
        bool isOpen;
    };

    static const LOG INITLOG{ L"", nullptr, false };

    LOG getlog(wchar_t logfile[]);

    void setupConsole();

    void WriteLine(LOG log, const char* text);

    void WriteLog(LOG log);
    void WriteParm(LOG log, Parm::PARM parm);
    void WriteIn(LOG log, In::IN in);

    void WriteSource(LOG log, In::IN in);
    void WriteSourceText(LOG log, const char* text, int size);

    void WriteDiagnostic(LOG log, Error::ERROR error);
    void Close(LOG log);

    void WriteLexTable(LOG log, LT::LexTable& lextable, IT::IdTable& idtable);
    void WriteIdTable(LOG log, IT::IdTable& idtable);

    std::string lexemename(char code);
    std::string lexemetext(const LT::Entry& entry, IT::IdTable& idtable);
    std::string cp1251ToUtf8(const char* data, int size);
}
