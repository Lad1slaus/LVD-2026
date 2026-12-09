#include "FST.h"

#include <algorithm>

namespace FST {
    bool execute(std::string_view text, const std::vector<NODE>& nodes) {
        std::vector<char> current(nodes.size());
        std::vector<char> next(nodes.size());
        current.front() = true;
        for (char symbol : text) {
            std::fill(next.begin(), next.end(), false);
            for (size_t state = 0; state < nodes.size(); ++state) {
                if (!current[state]) {
                    continue;
                }
                for (const RELATION& edge : nodes[state]) {
                    if (edge.symbol == symbol || edge.symbol == 0) {
                        next[edge.nnode] = true;
                    }
                }
            }
            std::swap(current, next);
        }
        return current.back();
    }
}
