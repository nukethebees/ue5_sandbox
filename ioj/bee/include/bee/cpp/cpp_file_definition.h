#pragma once

#include <bee/cpp/node_id.h>
#include <bee/indices.h>

#include <vector>

namespace bee::cpp {

struct CppFileDefinition {
    StringId path{};
    std::vector<NodeId> nodes;
};

}
