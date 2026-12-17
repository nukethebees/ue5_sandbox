#pragma once
#include <lispb/error_or.h>
#include <lispb/schema/declarations/bit_placement_flags.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/semantic_range.h>

#include <compare>
#include <cstdint>
#include <map>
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

struct BitTaggedCase {
    BitGuard guard;
    BitPlacementId payload;
};
struct BitChildren {
    std::vector<BitPlacementId> direct;
    std::vector<BitTaggedCase> alternatives;
};
struct BitFactory {
    std::string name;
    std::vector<BitGuard> guards;
    std::vector<BitPlacementId> inputs;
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
    BitChildren children;
    std::uint8_t boundary{};
    std::uint8_t hidden{};
    std::uint8_t read_only{};
    std::uint8_t addressable{};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct BitLayout {
    auto children(BitPlacementId parent) const -> BitChildren const& {
        return is_valid(parent) ? placements[parent.value].children : root;
    }

    std::optional<std::uint32_t> encoded_bits;
    std::uint32_t storage_bits{};
    std::optional<std::uint64_t> default_raw_value;
    std::vector<BitPlacement> placements;
    auto elements(SemanticRange range) const -> std::span<BitPlacement const> {
        return std::span{placements}.subspan(range.begin, range.count);
    }
    std::map<lispb::ChildOccurrenceId, SemanticRange> members;
    BitChildren root;
    std::vector<BitPlacementId> accessors;
    std::vector<BitFactory> factories;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto resolve_bit_layouts(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         std::span<TypeId const> order) -> ErrorOr<std::vector<BitLayout>>;
auto is_addressable(TypeGraph const& graph, BitPlacement const& placement) -> bool;
auto is_packed_projection(TypeGraph const& graph, TypeId type) -> bool;
}
