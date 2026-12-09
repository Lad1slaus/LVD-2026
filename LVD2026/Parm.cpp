#include "Parm.h"
#include "Error.h"
#include <array>
#include <cwchar>
#include <filesystem>
#include <windows.h>

namespace Parm {
    namespace {
        void copyvalue(const wchar_t* value, wchar_t* target) {
            if (value[0] == L'\0') {
                throw Error::geterror(101);
            }
            if (wcslen(value) >= PARM_MAX_SIZE) {
                throw Error::geterror(104);
            }
            wcscpy_s(target, PARM_MAX_SIZE, value);
        }

        bool matches(const wchar_t* argument, const wchar_t* key) {
            return wcsncmp(argument, key, wcslen(key)) == 0;
        }

        void checkDistinctPaths(const PARM& parm) {
            namespace fs = std::filesystem;
            const std::array<fs::path, 3> paths = { parm.in, parm.out, parm.log };
            std::array<std::wstring, 3> normalized;
            for (size_t index = 0; index < paths.size(); ++index) {
                const fs::path& path = paths[index];
                std::error_code error;
                const fs::path absolute = fs::absolute(path, error);
                const fs::path& full = error ? path : absolute;
                const fs::path resolved = fs::weakly_canonical(full, error);
                normalized[index] = error ? full.lexically_normal().native() : resolved.native();
            }
            for (size_t index = 0; index < paths.size(); ++index) {
                for (size_t previous = 0; previous < index; ++previous) {
                    std::error_code error;
                    if (CompareStringOrdinal(normalized[index].c_str(), -1,
                            normalized[previous].c_str(), -1, TRUE) == CSTR_EQUAL ||
                        fs::equivalent(paths[index], paths[previous], error))
                    {
                        throw Error::geterror(105);
                    }
                }
            }
        }
    }

    PARM getparm(int argc, wchar_t* argv[]) {
        PARM parm = {};

        struct Option {
            const wchar_t* prefix;
            wchar_t* value;
            const wchar_t* extension;
        };
        const Option options[] = {
            { PARM_IN, parm.in, nullptr },
            { PARM_OUT, parm.out, PARM_OUT_DEFAULT_EXT },
            { PARM_LOG, parm.log, PARM_LOG_DEFAULT_EXT }
        };
        for (int i = 1; i < argc; ++i) {
            if (wcscmp(argv[i], L"-trace") == 0) {
                if (parm.trace) {
                    throw Error::geterror(102);
                }
                parm.trace = true;
                continue;
            }
            const Option* chosen = nullptr;
            for (const Option& option : options) {
                if (matches(argv[i], option.prefix)) {
                    chosen = &option;
                    break;
                }
            }
            if (chosen == nullptr) {
                throw Error::geterror(103);
            }
            if (chosen->value[0] != L'\0') {
                throw Error::geterror(102);
            }
            copyvalue(argv[i] + wcslen(chosen->prefix), chosen->value);
        }

        if (parm.in[0] == L'\0') {
            throw Error::geterror(100);
        }
        for (const Option& option : options) {
            if (option.value[0] == L'\0') {
                if (wcslen(parm.in) + wcslen(option.extension) >= PARM_MAX_SIZE) {
                    throw Error::geterror(104);
                }
                wcscpy_s(option.value, PARM_MAX_SIZE, parm.in);
                wcscat_s(option.value, PARM_MAX_SIZE, option.extension);
            }
        }

        checkDistinctPaths(parm);
        return parm;
    }
}
