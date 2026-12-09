#pragma once
#include <string>

#include "Parm.h"
#include "In.h"
#include "Error.h"

namespace Out {
    void writeCode(const wchar_t* outFile, const std::string& code);

    void writeError(const wchar_t* outFile, const Error::ERROR& error);
}
