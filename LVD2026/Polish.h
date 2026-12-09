#pragma once

#include <vector>

#include <string>
#include <string_view>

#include "IT.h"
#include "LT.h"
#include "Tree.h"


namespace Polish {
    struct Item {
        char code;
        int idxTI;
        int sn;
        int col;
    };

    struct Converter {
        LT::LexTable& lextable;
        IT::IdTable& idtable;
        std::string_view source;
        std::vector<std::string> originalExpressions;
        std::vector<int> lengths;
        std::vector<int> conversionOrder;
        int position = 0;
        std::vector<Item> output;
    };

    Converter create(LT::LexTable& lextable, IT::IdTable& idtable, std::string_view source = {});
    int convert(Converter& converter, int position);
    bool converted(const Converter& converter, int position);
    int length(const Converter& converter, int position);
    std::string text(const Converter& converter, int position, bool labStyle = false);
    std::string originalText(const Converter& converter, int position);
    const std::vector<int>& order(const Converter& converter);

    void convertProgram(const Tree::Program& program, const Tree::Node& main, Converter& converter);

    bool PolishNotation(int position, LT::LexTable& lextable, IT::IdTable& idtable);
}
