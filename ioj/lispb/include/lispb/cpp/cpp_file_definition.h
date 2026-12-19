#pragma once

#include <lispb/cpp/node_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp {

struct CppFileDefinition {
    StringId path{};
    std::vector<NodeId> nodes;
};

}
