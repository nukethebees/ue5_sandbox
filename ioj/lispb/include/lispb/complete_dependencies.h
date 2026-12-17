#pragma once

#include <lispb/schema/indices.h>
#include <lispb/type_dependency_edge.h>

#include <cstdint>
#include <span>
#include <vector>

namespace lispb::schema {
class TypeGraph;
}

namespace lispb::detail {

struct TypeDependencies {
    std::vector<std::uint32_t> offsets;
    std::vector<schema::TypeId> targets;

    auto of(schema::TypeId type) const -> std::span<schema::TypeId const>;
};

auto dependency_ranges(std::size_t count, std::vector<TypeDependencyEdge> edges, bool unique)
    -> TypeDependencies;
auto complete_dependencies(schema::TypeGraph const& graph) -> TypeDependencies;

}
