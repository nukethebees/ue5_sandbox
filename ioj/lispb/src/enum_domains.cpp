#include "semantic_analysis.h"
#include <ioj/min_max.h>

#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <ranges>

namespace lispb {

auto SemanticAnalyzer::resolve_enum(TypeId id,
                                    TypeId owner,
                                    std::optional<std::uint8_t> requested_width) -> DiagnosticId {
    auto& enums{graph_.enums_};
    auto const values{enums.values(id)};
    auto const row{id.enumeration().value()};
    auto const enum_array{enums.enum_array[row]};

    auto const name{diagnostics_.strings().view(graph_.name(id))};
    auto const ctx{std::format("Enum '{}'", name)};

    std::size_t ordinal{};
    auto const helpers{enums.helpers[row]};
    auto const serialized{std::ranges::contains(helpers, LanguageKeyword::ToSerializedString) ||
                          std::ranges::contains(helpers, LanguageKeyword::TryParseSerialized)};

    if (values.empty()) {
        return diagnostics_.add<DiagnosticKind::MustHaveValues>({}, ctx);
    }

    auto const& codes{enums.enumerator_code};
    auto minimum{codes[values.front()]};
    auto maximum{minimum};
    std::size_t distinct_count{};

    for (auto const value : values) {
        auto const key{enums.enumerator_name[value]};
        auto const code{enums.enumerator_code[value]};

        auto const previous{std::views::iota(values.front(), value)};
        if (std::ranges::contains(
                previous, key, [&](std::uint32_t prior) { return enums.enumerator_name[prior]; })) {
            return diagnostics_.add<DiagnosticKind::ContainsDuplicateName>(
                {}, ctx, diagnostics_.strings().view(key));
        }

        auto const spelling{diagnostics_.strings().view(key)};
        if (enum_array && code != SignedMagnitude{ordinal}) {
            return diagnostics_
                .add<DiagnosticKind::EnumArrayEnumValueMustHaveTheZeroBasedContiguous>(
                    {}, name, spelling, ordinal);
        }

        if (auto const label{enums.enumerator_serialized_name[value]}; label.value) {
            if (std::ranges::contains(previous, label, [&](std::uint32_t prior) {
                    return enums.enumerator_serialized_name[prior];
                })) {
                return diagnostics_.add<DiagnosticKind::ContainsDuplicateName>(
                    {}, ctx + " serialized names", diagnostics_.strings().view(label));
            }
        } else if (serialized) {
            return diagnostics_.add<DiagnosticKind::ValueRequiresASerializedName>(
                {}, ctx, spelling);
        }

        auto const groups{enums.enumerator_groups[value]};
        auto const group_count{groups.size()};

        for (std::size_t index{}; index < group_count; ++index) {
            auto const group{groups[index]};

            if (std::ranges::contains(groups.first(index), group)) {
                return diagnostics_.add<DiagnosticKind::ContainsDuplicateName>(
                    {}, ctx + " enumerator groups", diagnostics_.strings().view(group));
            }
        }

        auto const alias{
            std::ranges::find(previous, code, [&](std::uint32_t prior) { return codes[prior]; })};
        if (alias == previous.end()) {
            ++distinct_count;
        } else if (!std::ranges::is_permutation(groups, enums.enumerator_groups[*alias])) {
            return diagnostics_
                .add<DiagnosticKind::AliasesWithTheSameNumericValueMustHaveIdenticalGroups>({},
                                                                                            ctx);
        }

        minimum = std::min(minimum, code);
        maximum = std::max(maximum, code);
        ++ordinal;
    }

    auto const unique_codes{distinct_count == values.size()};
    auto const required{minimum_packed_integer_bits(minimum, maximum, minimum.negative)};
    if (!required) {
        return diagnostics_.add<DiagnosticKind::EnumDomainOverflow>({}, ctx);
    }

    if (requested_width && *requested_width < *required) {
        return diagnostics_.add<DiagnosticKind::InsufficientEnumBitWidth>(
            {}, name, *required, *requested_width);
    }

    enums.signedness[row] = minimum.negative;
    assert(row < graph_.bit_widths_[id.kind()].size());
    graph_.bit_widths_[id.kind()][row] = requested_width.value_or(*required);

    auto const requests_{enums.contiguous_groups[row]};
    std::size_t index{};
    for (auto key : requests_) {
        auto const context{
            std::format("{} contiguous group '{}'", ctx, diagnostics_.strings().view(key))};
        auto const members{enums.distinct_members(id, key)};
        if (members.empty()) {
            return diagnostics_.add<DiagnosticKind::IsUnknown>({}, context);
        }

        if (std::ranges::contains(requests_.first(index), key)) {
            return diagnostics_.add<DiagnosticKind::ContainsDuplicateName>(
                {}, ctx + " contiguous groups", diagnostics_.strings().view(key));
        }
        ++index;

        auto const count{members.size()};
        for (std::size_t i{1}; i < count; ++i) {
            if (!consecutive(codes[members[i - 1]], codes[members[i]])) {
                return diagnostics_.add<DiagnosticKind::HasAGapInItsNumericValues>({}, context);
            }
        }
    }

    if (std::ranges::contains(helpers, lispb::LanguageKeyword::Formatter) &&
        !std::ranges::contains(helpers, lispb::LanguageKeyword::ToString)) {
        return diagnostics_.add<DiagnosticKind::EnumFormatterRequiresTheToStringHelper>({}, name);
    }

    if (std::ranges::contains(helpers, lispb::LanguageKeyword::CycleNext) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::CyclePrevious)) {
        if (!unique_codes) {
            return diagnostics_
                .add<DiagnosticKind::EnumCyclingRequiresRealValuesWithKnownUniqueCodes>({}, ctx);
        }
    }

    auto const has_string_lookup{
        std::ranges::contains(helpers, lispb::LanguageKeyword::ToString) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::ToDisplayString) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::ToSerializedString)};
    if (has_string_lookup && !unique_codes) {
        return diagnostics_.add<DiagnosticKind::EnumStringConversionsRequireKnownUniqueCodes>({},
                                                                                              name);
    }

    if (owner.kind() == TypeKind::TaggedUnion && (!unique_codes || minimum.negative)) {
        return diagnostics_.add<DiagnosticKind::TaggedUnionNeedsUniqueNonnegativeNumericTagCodes>(
            {}, declaration_name(owner));
    }

    if (!minimum.negative && maximum.magnitude - minimum.magnitude == distinct_count - 1) {
        enums.contiguous[row] = ioj::MinMax<std::uint64_t>{minimum.magnitude, maximum.magnitude};
    }

    return {};
}
}
