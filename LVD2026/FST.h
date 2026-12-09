#pragma once

#include <vector>

#include <string_view>

namespace FST {
    struct RELATION {
        char symbol;
        short nnode;
    };

    using NODE = std::vector<RELATION>;

    bool execute(std::string_view text, const std::vector<NODE>& nodes);
}
