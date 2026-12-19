#include "schema_analysis.h"
#include <ioj/min_max.h>

#include <lispb/declaration_indices.h>
#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>

namespace lispb {

auto SchemaAnalyzer::resolve_enum(TypeId id, std::optional<std::uint8_t> requested_width)
    -> DiagnosticId {
    auto& enums{graph.enums};
    auto const values{enums.values(id)};
    auto const row{Enums::Indexing::offset(id)};
    auto const metadata{enums.metadata.view().resolve()};
    auto const enum_array{metadata.enum_array()[row]};

    auto const name{diagnostics.strings().view(graph.name(id))};
    auto const ctx{std::format("Enum '{}'", name)};

    std::size_t ordinal{};
    auto const helpers{enums.helpers[id]};
    auto const serialized{std::ranges::contains(helpers, LanguageKeyword::to_serialized_string) ||
                          std::ranges::contains(helpers, LanguageKeyword::try_parse_serialized)};

    if (values.empty()) {
        return diagnostics.add<DiagnosticKind::must_have_values>({}, ctx);
    }

    auto first{values.front()};
    auto last{first};
    auto const& codes{enums.enumerator_code};
    std::size_t distinct_count{};

    for (auto const value : values) {
        auto const key{enums.enumerator_name[value]};
        auto const code{enums.enumerator_code[value]};

        auto const previous{declaration_ids<EnumeratorId>(declaration_range(
            enums.value_ranges[id].offset, Enums::EnumeratorIndexing::offset(value)))};
        if (std::ranges::contains(
                previous, key, [&](EnumeratorId prior) { return enums.enumerator_name[prior]; })) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, ctx, diagnostics.strings().view(key));
        }

        auto const spelling{diagnostics.strings().view(key)};
        if (enum_array && code != SignedMagnitude{ordinal}) {
            return diagnostics
                .add<DiagnosticKind::enum_array_enum_value_must_have_the_zero_based_contiguous>(
                    {}, name, spelling, ordinal);
        }

        if (auto display{enums.enumerator_display_name[value]};
            display && diagnostics.strings().view(*display).empty()) {
            return diagnostics.add<DiagnosticKind::must_not_be_empty>(
                {}, std::format("{} value '{}' display name", ctx, spelling));
        }

        if (auto label{enums.enumerator_serialized_name[value]}) {
            if (diagnostics.strings().view(*label).empty()) {
                return diagnostics.add<DiagnosticKind::must_not_be_empty>(
                    {}, std::format("{} value '{}' serialized name", ctx, spelling));
            }

            if (std::ranges::contains(previous, label, [&](EnumeratorId prior) {
                    return enums.enumerator_serialized_name[prior];
                })) {
                return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                    {}, ctx + " serialized names", diagnostics.strings().view(*label));
            }
        } else if (serialized) {
            return diagnostics.add<DiagnosticKind::value_requires_a_serialized_name>(
                {}, ctx, spelling);
        }

        auto const groups{enums.enumerator_groups[value]};
        auto const group_count{groups.size()};

        for (std::size_t index{}; index < group_count; ++index) {
            auto const group{groups[index]};

            if (std::ranges::contains(groups.first(index), group)) {
                return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                    {}, ctx + " enumerator groups", diagnostics.strings().view(group));
            }
        }

        auto const alias{
            std::ranges::find(previous, code, [&](EnumeratorId prior) { return codes[prior]; })};
        if (alias == previous.end()) {
            ++distinct_count;
        } else if (!std::ranges::is_permutation(groups, enums.enumerator_groups[*alias])) {
            return diagnostics.add<
                DiagnosticKind::aliases_with_the_same_numeric_value_must_have_identical_groups>(
                {}, ctx);
        }

        if (code < codes[first]) {
            first = value;
        }
        if (code > codes[last]) {
            last = value;
        }
        ++ordinal;
    }

    auto const unique_codes{distinct_count == values.size()};
    metadata.unique_codes()[row] = unique_codes;
    auto const minimum{codes[first]};
    auto const maximum{codes[last]};
    auto const required{minimum_packed_integer_bits(minimum, maximum, minimum.negative)};
    if (!required) {
        return diagnostics.add<DiagnosticKind::enum_domain_overflow>({}, ctx);
    }

    if (requested_width && *requested_width < *required) {
        return diagnostics.add<DiagnosticKind::insufficient_enum_bit_width>(
            {}, name, *required, *requested_width);
    }

    metadata.minimum_value()[row] = minimum;
    metadata.width()[row] = requested_width.value_or(*required);

    auto const requests{enums.contiguous_groups[id]};
    std::size_t index{};
    for (auto key : requests) {
        auto const context{
            std::format("{} contiguous group '{}'", ctx, diagnostics.strings().view(key))};
        auto const members{enums.distinct_members(id, key)};
        if (members.empty()) {
            return diagnostics.add<DiagnosticKind::is_unknown>({}, context);
        }

        if (std::ranges::contains(requests.first(index), key)) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, ctx + " contiguous groups", diagnostics.strings().view(key));
        }
        ++index;

        auto const count{members.size()};
        for (std::size_t i{1}; i < count; ++i) {
            if (!consecutive(codes[members[i - 1]], codes[members[i]])) {
                return diagnostics.add<DiagnosticKind::has_a_gap_in_its_numeric_values>({},
                                                                                        context);
            }
        }
    }

    if (std::ranges::contains(helpers, lispb::LanguageKeyword::formatter) &&
        !std::ranges::contains(helpers, lispb::LanguageKeyword::to_string)) {
        return diagnostics.add<DiagnosticKind::enum_formatter_requires_the_to_string_helper>({},
                                                                                             name);
    }

    if (std::ranges::contains(helpers, lispb::LanguageKeyword::cycle_next) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::cycle_previous)) {
        if (!unique_codes) {
            return diagnostics
                .add<DiagnosticKind::enum_cycling_requires_real_values_with_known_unique_codes>(
                    {}, ctx);
        }
    }

    auto const has_string_lookup{
        std::ranges::contains(helpers, lispb::LanguageKeyword::to_string) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::to_display_string) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::to_serialized_string)};
    if (has_string_lookup && !unique_codes) {
        return diagnostics.add<DiagnosticKind::enum_string_conversions_require_known_unique_codes>(
            {}, name);
    }

    metadata.first()[row] = first;
    metadata.last()[row] = last;

    if (!minimum.negative && maximum.magnitude - minimum.magnitude == distinct_count - 1) {
        metadata.contiguous()[row] =
            ioj::MinMax<std::uint64_t>{minimum.magnitude, maximum.magnitude};
    }

    return {};
}
}
