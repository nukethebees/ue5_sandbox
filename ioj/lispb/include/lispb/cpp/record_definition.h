#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp {

struct RecordDefinition {
    Syntax name{};
    std::vector<NodeId> children;
    std::vector<CppTypeId> bases;
    std::vector<StringId> dependencies;
};

}
