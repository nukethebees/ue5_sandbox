#pragma once

#include <ioj/min_max.h>

#include <lispb/error_or.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/enum_signedness.h>
#include <lispb/schema/indices.h>
#include <lispb/signed_magnitude.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <vector>

namespace lispb {
class Declarations;
struct Manifest;
}

namespace lispb::schema {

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
    IndexedColumn<std::optional<ioj::MinMax<std::uint64_t>>, OneBasedIndex<EnumDomainId>>
        contiguous;
    IndexedColumn<std::optional<SignedMagnitude>, OneBasedIndex<EnumDomainId>> largest;
    IndexedColumn<std::optional<std::uint8_t>, OneBasedIndex<EnumDomainId>> width;
    IndexedColumn<EnumIndex, OneBasedIndex<EnumDomainId>> indices;

    EnumDomains() = default;
    explicit EnumDomains(lispb::Declarations const& declarations);
    auto append(Diagnostics& diagnostics, lispb::DeclarationHandle declaration, bool generated)
        -> DiagnosticId;
    auto find(lispb::DeclarationHandle declaration) const -> EnumDomainId;
    auto values(EnumDomainId id) const -> std::span<lispb::EnumeratorId const>;
    auto code(EnumDomainId id, std::size_t ordinal) const -> std::optional<SignedMagnitude>;
    // Include sentinel codes, exclude the count enumerator; gaps, unknowns and negatives have no
    // range.
    auto contiguous_value_range(EnumDomainId id) const -> std::optional<ioj::MinMax<std::uint64_t>>;

    IndexedColumn<std::optional<SignedMagnitude>, OneBasedIndex<EnumDomainId>> minimum_value;
    IndexedColumn<EnumSignedness, OneBasedIndex<EnumDomainId>> signedness;
    IndexedColumn<lispb::EnumeratorId, OneBasedIndex<EnumDomainId>> count_value;

  private:
    lispb::Declarations const* declarations_{};
    std::vector<EnumDomainId> declarations_to_domains_;
    IndexedColumn<lispb::SchemaRange<lispb::EnumeratorId>, OneBasedIndex<EnumDomainId>> values_;
    IndexedColumn<std::uint32_t, OneBasedIndex<EnumDomainId>> code_offsets_;
    std::vector<std::optional<SignedMagnitude>> codes_;
};

}
