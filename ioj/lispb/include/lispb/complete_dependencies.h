#pragma once

#include <lispb/error_or.h>
#include <lispb/schema/indices.h>

#include <cstdint>
#include <span>
#include <vector>

namespace lispb::schema {
class TypeGraph;
}

namespace lispb::detail {

struct CompleteDependencies {
    std::vector<std::uint32_t> offsets;
    std::vector<schema::TypeId> targets;

    auto of(schema::TypeId type) const -> std::span<schema::TypeId const>;
};

auto is_record_signature(schema::TypeUseId use, schema::TypeGraph const& graph) -> bool;
auto complete_dependencies(schema::TypeGraph const& graph) -> CompleteDependencies;
auto validate_complete_definition_cycles(Diagnostics& diagnostics,
                                         schema::TypeGraph const& graph,
                                         CompleteDependencies const& dependencies) -> DiagnosticId;

}
