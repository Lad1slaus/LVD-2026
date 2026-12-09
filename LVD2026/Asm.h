#pragma once

#include <string>

#include "IT.h"
#include "Sem.h"
#include "Tree.h"

namespace Asm {
    struct Result {
        std::string code;
    };

    Result generate(const Tree::Program& program, const Tree::Node& main,
        const IT::IdTable& idtable, const Sem::Result& semantics);
}
