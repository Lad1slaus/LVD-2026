#include "Tree.h"
#include "Error.h"
#include "LT.h"

#include <algorithm>
#include <sstream>

namespace Tree {
    namespace {
        std::string symbolText(GRBALPHABET symbol) {
            if (GRB::isT(symbol)) {
                return std::string(1, GRB::alphabet_to_char(symbol));
            }
            return std::string("N") + GRB::alphabet_to_char(symbol);
        }

        void dumpNode(const Node& node, int depth, std::string& out) {
            constexpr int maxIndentedDepth = 48;
            out.append(static_cast<size_t>(std::min(depth, maxIndentedDepth)) * 2, ' ');
            if (depth > maxIndentedDepth) {
                out += "[глубина " + std::to_string(depth) + "] ";
            }
            out += symbolText(node.symbol);
            if (Tree::isTerminal(node)) {
                if (node.position >= 0) {
                    std::ostringstream position;
                    position << " @" << node.position;
                    out += position.str();
                }
            }
            else {
                std::ostringstream rule;
                rule << " [правило " << node.rule << ", цепочка " << node.chain << "]";
                out += rule.str();
            }
            out += '\n';

            for (const Node& child : node.children) {
                dumpNode(child, depth + 1, out);
            }
        }

        void dumpEdgeNode(const Node& node, int& identifier, std::string& out) {
            const int current = identifier++;
            for (const Node& child : node.children) {
                const int childId = identifier;
                std::ostringstream edge;
                edge << "  n" << current << " -> n" << childId
                     << " [label=\"" << symbolText(node.symbol) << "\"];\n";
                out += edge.str();
                dumpEdgeNode(child, identifier, out);
            }
        }
    }

    std::size_t findLabel(const Node& node, char code) {
        for (std::size_t index = 0; index < node.children.size(); ++index) {
            if (Tree::isLabel(node.children[index], code)) {
                return index;
            }
        }
        return node.children.size();
    }

    Program collectProgram(const Node& root) {
        if (Tree::isTerminal(root) || root.children.empty()) {
            throw Error::geterror(600);
        }

        Program program;
        const Node* current = &root;
        while (current != nullptr && !current->children.empty()) {
            const Node& first = current->children.front();
            const bool global = Tree::isLabel(first, LEX_UINT) || Tree::isLabel(first, LEX_CHAR);
            if (!global && !Tree::isLabel(first, LEX_FUNCTION) && !Tree::isLabel(first, LEX_PROCEDURE)) {
                break;
            }
            auto& group = global ? program.globals : program.definitions;
            group.push_back(current);
            const Node& tail = current->children.back();
            current = tail.symbol == GRB::N(global ? 'S' : 'K') ? &tail : nullptr;
        }
        return program;
    }

    void dump(const Node& root, std::string& out) {
        dumpNode(root, 0, out);
    }

    void dumpEdges(const Node& root, std::string& out) {
        int identifier = 0;
        dumpEdgeNode(root, identifier, out);
    }
}
