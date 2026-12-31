#pragma once

#include <ioj/s7/node_index.h>

namespace ioj::s7 {
// Borrow a node index; retain the original AST until the node is decoded.
struct RawNode {
    NodeIndex index{};
};
}
