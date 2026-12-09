#pragma once

#include <vector>

#include <cstddef>
#include <string>

#include "GRB.h"


namespace Tree {
    struct Node {
        GRBALPHABET symbol = 0;
        int position = -1;
        int rule = -1;
        int chain = -1;
        std::vector<Node> children;
    };

    inline bool isTerminal(const Node& node) {
        return GRB::isT(node.symbol);
    }

    inline bool isLabel(const Node& node, char code) {
        return isTerminal(node) && GRB::alphabet_to_char(node.symbol) == code;
    }

    std::size_t findLabel(const Node& node, char code);

    struct Program {
        std::vector<const Node*> globals;
        std::vector<const Node*> definitions;
    };

    Program collectProgram(const Node& root);

    void dump(const Node& root, std::string& out);

    void dumpEdges(const Node& root, std::string& out);
}
