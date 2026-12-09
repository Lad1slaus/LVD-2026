#pragma once

#include <vector>

#include <string>

using GRBALPHABET = short;

namespace GRB {
    using Chain = std::vector<GRBALPHABET>;

    constexpr GRBALPHABET T(char value) { return static_cast<GRBALPHABET>(value); }
    constexpr GRBALPHABET N(char value) { return static_cast<GRBALPHABET>(-value); }
    constexpr bool isT(GRBALPHABET symbol) { return symbol > 0; }
    constexpr char alphabet_to_char(GRBALPHABET symbol) {
        return static_cast<char>(isT(symbol) ? symbol : -symbol);
    }

    struct Rule {
        GRBALPHABET nn;
        int iderror;
        std::vector<Chain> chains;
    };

    struct Greibach {
        GRBALPHABET startN;
        GRBALPHABET stbottomT;
        std::vector<Rule> rules;
    };

    short getNextChain(const Rule& rule, GRBALPHABET terminal, short index);
    std::string getCRule(const Rule& rule, short index);
    short getRule(const Greibach& grammar, GRBALPHABET left);
    Greibach getGreibach();
}
