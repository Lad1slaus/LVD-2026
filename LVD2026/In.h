#pragma once


#define IN_MAX_LEN_TEXT (8 * 1024 * 1024)
#define IN_CODE_ENDL '\n'
#define IN_CODE_TAB '\t'

namespace In {
    struct IN {
        enum { T = 1024, F = 2048, I = 4096 };
        int size;
        int lines;
        int ignor;
        char* text;
        int* sourceColumns;
        int code[256];
    };

    IN getin(wchar_t infile[]);
}
