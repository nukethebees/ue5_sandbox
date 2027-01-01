#pragma once

#include <bee/cpp/indices.h>
#include <bee/cpp/node_id.h>
#include <bee/cpp/syntax.h>
#include <bee/indices.h>

#include <vector>

namespace bee::cpp {

struct RecordDefinition {
    Syntax name{};
    std::vector<NodeId> children;
    std::vector<CppTypeId> bases;
    std::vector<StringId> dependencies;
};

}
