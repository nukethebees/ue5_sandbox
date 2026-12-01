#pragma once

#include <codegen/ast/indices.h>
#include <codegen/ast/nodes.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::codegen::detail {

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct DeclarationEmission {
    Nodes header_prefix;
    Nodes header;
    Nodes header_immediate_global;
    Nodes source;
    Nodes header_global;
    Nodes reader_declarations;
    std::vector<StringId> reader_includes;
    std::vector<StringId> writer_includes;
    bool has_writer{};
    bool format_generated{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

}
