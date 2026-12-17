#pragma once
#include <lispb/error_or.h>
#include <lispb/schema/declarations/bit_placement_flags.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/indices.h>

#include <compare>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace lispb::schema {

struct BitGuard {
    std::string path;
    std::uint32_t offset{};
    std::uint32_t bits{};
    std::uint64_t value{};
    TypeId enumeration;
    EnumeratorId enumerator;
};

struct BitAlternativeKey {
    auto operator<=>(BitAlternativeKey const&) const = default;

    ChildOccurrenceId child;
    BitPlacementId parent;
};

struct BitTaggedCase {
    ChildOccurrenceId child;
    BitPlacementId parent;
    BitGuard guard;
};

struct BitPlacement {
    ChildOccurrenceId child;
    TypeId type;
    std::string path;
    BitPlacementId parent;
    std::uint32_t offset{};
    std::uint32_t bits{};
    lispb::BitPlacementFlags flags;
    std::vector<BitGuard> guards;
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct BitLayout {
    auto append_placement(BitPlacement placement) -> BitPlacementId;

    std::optional<std::uint32_t> encoded_bits;
    std::uint32_t storage_bits{};
    std::optional<std::uint64_t> default_raw_value;
    std::vector<BitPlacement> placements;
    std::vector<BitTaggedCase> tagged_cases;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto resolve_bit_layouts(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         std::span<TypeId const> order) -> ErrorOr<std::vector<BitLayout>>;
auto is_addressable(TypeGraph const& graph, BitPlacement const& placement) -> bool;
auto is_packed_projection(TypeGraph const& graph, TypeId type) -> bool;
auto is_tagged_payload_boundary(TypeGraph const& graph,
                                TypeId root,
                                BitLayout const& layout,
                                BitPlacement const& placement) -> bool;
auto inside_tagged_payload_boundary(TypeGraph const& graph,
                                    TypeId root,
                                    BitLayout const& layout,
                                    BitPlacementId parent) -> bool;
auto inside_tagged_union(TypeGraph const& graph,
                         TypeId root,
                         BitLayout const& layout,
                         BitPlacement const& placement) -> bool;

}
