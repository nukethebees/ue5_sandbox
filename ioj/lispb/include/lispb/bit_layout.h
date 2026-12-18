#pragma once
#include <lispb/bit_placement_flags.h>
#include <lispb/declaration_indices.h>
#include <lispb/error_or.h>
#include <lispb/schema_indices.h>
#include <lispb/semantic_range.h>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace lispb {

struct BitGuard {
    std::string path;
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

struct BitPlacement {
    ResolvedChildId child;
    TypeId type;
    std::string path;
    BitPlacementId parent;
    std::uint32_t offset{};
    std::uint32_t bits{};
    lispb::BitPlacementFlags flags;
    std::vector<BitGuard> guards;
    BitChildren children;
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct BitLayout {
    auto children(BitPlacementId parent) const -> BitChildren const& {
        return is_valid(parent) ? placements[parent.value].children : root;
    }

    auto elements(SemanticRange range) const -> std::span<BitPlacement const> {
        return std::span{placements}.subspan(range.begin, range.count);
    }

    std::optional<std::uint32_t> encoded_bits;
    std::optional<std::uint64_t> default_raw_value;
    std::vector<BitPlacement> placements;
    std::map<ResolvedChildId, SemanticRange> members;
    BitChildren root;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto resolve_bit_layouts(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         ChildOccurrences const& children,
                         Enumerators const& enumerators,
                         std::span<TypeId const> order) -> ErrorOr<std::vector<BitLayout>>;
}
