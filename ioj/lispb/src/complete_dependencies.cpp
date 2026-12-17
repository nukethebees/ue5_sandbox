#include <lispb/complete_dependencies.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/schema/declarations/type_reference_kind.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_definition_kind.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>
#include <lispb/type_dependency_edge.h>

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <span>
#include <utility>

namespace lispb::detail {

auto TypeDependencies::of(schema::TypeId type) const -> std::span<schema::TypeId const> {
    return std::span{targets}.subspan(offsets[type.value],
                                      offsets[type.value + 1] - offsets[type.value]);
}

static auto is_record_signature(schema::TypeUseId const use, schema::TypeGraph const& graph)
    -> bool {
    return graph.kind(use) != TypeReferenceKind::ordinary && graph.owner(use) &&
           graph.definition(*graph.owner(use)).kind() == schema::TypeDefinitionKind::record;
}

auto complete_dependencies(schema::TypeGraph const& graph) -> TypeDependencies {
    using namespace lispb::schema;
    std::vector<TypeDependencyEdge> edges;
    auto const& definitions{graph.definitions()};
    auto const count{static_cast<std::uint32_t>(graph.types().size())};
    for (std::uint32_t index{}; index < count; ++index) {
        auto const owner{TypeId{index}};
        auto dependency = [&](ResolvedOccurrenceId reference) {
            if (is_valid(reference) && !graph.strings().view(graph.cpp_spelling(owner)).empty() &&
                !graph.strings()
                     .view(graph.cpp_spelling(graph.occurrences().type[reference]))
                     .empty() &&
                !graph.forward_eligible(reference)) {
                edges.push_back({owner, graph.occurrences().type[reference]});
            }
        };
        if (graph.definition(owner).kind() == TypeDefinitionKind::record) {
            for (auto const& [key, group] :
                 definitions.records.fields[graph.definition(owner)].accessors) {
                dependency(group.enumeration);
            }
        }
        if (is_packed_projection(graph, owner)) {
            auto const& placements{graph.bit_layout(owner).placements};
            for (auto const& placement : placements) {
                auto const kind{graph.definition(placement.type).kind()};
                auto const parent_type{schema::is_valid(placement.parent)
                                           ? placements[placement.parent.value].type
                                           : owner};
                auto const tagged_payload{placement.flags.alternative() &&
                                          graph.definition(parent_type).kind() ==
                                              TypeDefinitionKind::tagged_union};
                if (kind == TypeDefinitionKind::enumeration ||
                    ((kind == TypeDefinitionKind::record ||
                      kind == TypeDefinitionKind::tagged_union || tagged_payload) &&
                     is_packed_projection(graph, placement.type))) {
                    dependency(definitions.children.semantic_type[placement.child]);
                }
            }
            continue;
        }
        switch (graph.definition(owner).kind()) {
            case TypeDefinitionKind::enum_array:
                dependency(definitions.enum_arrays.index_type[graph.definition(owner)]);
                dependency(definitions.enum_arrays.value_type[graph.definition(owner)]);
                break;
            case TypeDefinitionKind::record: {
                for (auto const id : definitions.records.members_of(graph.definition(owner))) {
                    dependency(definitions.children.semantic_type[id]);
                }
                break;
            }
            case TypeDefinitionKind::soa: {
                for (auto const id : definitions.soas.columns_of(graph.definition(owner))) {
                    dependency(definitions.soa_columns.semantic_type[id]);
                }
                break;
            }
            default:
                break;
        }
    }
    for (auto const use : graph.type_uses()) {
        if (is_record_signature(use, graph) &&
            graph.occurrences().type[graph.target(use)] != *graph.owner(use) &&
            !graph.forward_eligible(graph.target(use))) {
            edges.push_back({*graph.owner(use), graph.occurrences().type[graph.target(use)]});
        }
    }
    return dependency_ranges(count, std::move(edges), false);
}
auto dependency_ranges(std::size_t count, std::vector<TypeDependencyEdge> edges, bool unique)
    -> TypeDependencies {
    std::ranges::stable_sort(edges, {}, &TypeDependencyEdge::owner);
    TypeDependencies result;
    result.offsets.reserve(count + 1);
    result.targets.reserve(edges.size());
    std::size_t position{};
    for (std::uint32_t index{}; index < count; ++index) {
        result.offsets.push_back(static_cast<std::uint32_t>(result.targets.size()));
        while (position < edges.size() && edges[position].owner.value == index) {
            auto const target{edges[position++].target};
            if (!unique || !std::ranges::contains(
                               std::span{result.targets}.subspan(result.offsets.back()), target)) {
                result.targets.push_back(target);
            }
        }
    }
    result.offsets.push_back(static_cast<std::uint32_t>(result.targets.size()));
    return result;
}

}
