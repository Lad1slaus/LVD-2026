#pragma once

#include <string>

#define ERROR_MAXSIZE_MESSAGE 200
#define ERROR_MAXSIZE_CODE 8

namespace Error {
    struct ERROR {
        int id;
        char message[ERROR_MAXSIZE_MESSAGE];
        struct IN {
            int line;
            int col;
        } inext;
        char code[ERROR_MAXSIZE_CODE];
    };

    ERROR geterror(int id);

    ERROR geterrorin(int id, int line = -1, int col = -1);

    std::string format(const ERROR& error);

    bool iswarning(int id);
}
