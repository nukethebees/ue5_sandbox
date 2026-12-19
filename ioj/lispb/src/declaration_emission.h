#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/nodes.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::detail {

struct DeclarationEmission {
    Nodes header_prefix;
    Nodes header;
    Nodes header_immediate_global;
    Nodes header_global;
    Nodes reader_declarations;
    std::vector<StringId> reader_includes;
};

}
