#pragma once

#include <ioj/min_max.h>

#include <lispb/error_or.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/enum_signedness.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/semantic_range.h>
#include <lispb/signed_magnitude.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace lispb {
class TypeGraph;

struct EnumGroup {
    StringId name;
    std::vector<std::size_t> ordered;
    std::vector<std::size_t> distinct;
    std::uint8_t known{1};
};

struct EnumIndex {
    std::map<StringId, std::size_t> by_name;
    std::vector<EnumGroup> groups;
    std::map<StringId, ioj::MinMax<std::size_t>> ranges;
    std::vector<EnumeratorId> dense;
    std::set<SignedMagnitude> live;
    std::vector<bool> live_ordinals;
    std::uint8_t unique_codes{};
    std::uint8_t nonnegative{};
    EnumeratorId first;
    EnumeratorId last;
    std::uint8_t known{1};
};

struct EnumDomains {
    using Index = TaggedIndex<TypeId, LanguageKeyword::enum_>;
    IndexedColumn<std::optional<ioj::MinMax<std::uint64_t>>, Index> contiguous;
    IndexedColumn<std::optional<SignedMagnitude>, Index> largest;
    IndexedColumn<std::optional<std::uint8_t>, Index> width;
    IndexedColumn<EnumIndex, Index> indices;

    auto append(Diagnostics& diagnostics, TypeGraph const& graph, TypeId declaration)
        -> DiagnosticId;
    auto code(TypeId id, std::size_t ordinal) const -> std::optional<SignedMagnitude>;
    // Include sentinel codes, exclude the count enumerator; gaps, unknowns and negatives have no
    // range.
    auto contiguous_value_range(TypeId id) const -> std::optional<ioj::MinMax<std::uint64_t>>;

    IndexedColumn<std::optional<SignedMagnitude>, Index> minimum_value;
    IndexedColumn<EnumSignedness, Index> signedness;
    IndexedColumn<lispb::EnumeratorId, Index> count_value;

  private:
    IndexedColumn<SemanticRange, Index> code_ranges_;
    std::vector<std::optional<SignedMagnitude>> codes_;
};

}
