#pragma once

#include <vector>


#include "Error.h"
#include "IT.h"
#include "LT.h"
#include "Tree.h"


namespace Sem {
    enum CharPromotion { None, Then, Else };

    struct Result {
        std::vector<Error::ERROR> warnings;
        const Tree::Node* main = nullptr;

        std::vector<int> resolution;
        std::vector<IT::IDDATATYPE> outputTypes;
        std::vector<CharPromotion> ternaryPromotion;
    };

    Result analysis(const Tree::Program& program, LT::LexTable& lextable, IT::IdTable& idtable);
}
