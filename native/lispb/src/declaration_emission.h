#pragma once

#include <codegen/ast/indices.h>
#include <codegen/ast/nodes.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::codegen::detail {

struct DeclarationEmission {
    Nodes header_prefix;
    Nodes header;
    Nodes header_immediate_global;
    Nodes source;
    Nodes header_global;
    Nodes reader_declarations;
    std::vector<StringId> reader_includes;
    Nodes writer_declarations;
    std::vector<StringId> writer_includes;
    bool format_generated{};
};

}
