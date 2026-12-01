#pragma once

#include <codegen/schema/bit_placement_flags.h>
#include <lispb/schema/indices.h>

#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::schema {

struct BitGuard {
    std::string path;
    std::uint32_t offset{};
    std::uint32_t bits{};
    std::uint64_t value{};
    TypeId enumeration;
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
    std::string source_path;
    BitPlacementId parent;
    std::uint32_t offset{};
    std::uint32_t bits{};
    std::uint32_t extent{};
    codegen::BitPlacementFlags flags;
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

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct BitLayoutOverrides {
    std::map<std::string, std::uint32_t> field_bits;
    std::optional<std::uint32_t> storage_bits;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto resolve_bit_layout(TypeGraph const& graph,
                        TypeId type,
                        BitLayoutOverrides const& overrides = {}) -> BitLayout;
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
auto packed_storage_bits(std::string_view spelling) -> std::optional<std::uint32_t>;

}
