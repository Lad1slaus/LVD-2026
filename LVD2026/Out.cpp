#include "Out.h"

#include <fstream>

namespace Out {
    namespace {
        void open(std::ofstream& stream, const wchar_t* outFile) {
            stream.open(outFile, std::ios::out | std::ios::trunc | std::ios::binary);
            if (!stream.is_open()) {
                throw Error::geterror(113);
            }
        }
    }

    void writeCode(const wchar_t* outFile, const std::string& code) {
        std::ofstream stream;
        open(stream, outFile);
        stream.write(code.data(), static_cast<std::streamsize>(code.size()));
        stream.close();
        if (!stream) {
            throw Error::geterror(115);
        }
    }

    void writeError(const wchar_t* outFile, const Error::ERROR& error) {
        writeCode(outFile, Error::format(error) + '\n');
    }
}
