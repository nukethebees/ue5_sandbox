#include "schema_analysis.h"
#include <ioj/index_span.h>
#include <ioj/min_max.h>

#include <lispb/declaration_indices.h>
#include <lispb/diagnostics.h>
#include <lispb/enumerators.h>
#include <lispb/enums.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <vector>

namespace lispb {

auto SchemaAnalyzer::resolve_enum(TypeId id,
                                  std::optional<std::uint8_t> requested_width,
                                  std::optional<StringId> count_name,
                                  std::span<StringId const> contiguous_groups) -> DiagnosticId {
    auto& enums{graph.enums};
    auto const values{enums.values[id]};
    auto const row{Enums::Indexing::offset(id)};
    auto const metadata{enums.metadata.view().resolve()};
    auto const enum_array{metadata.enum_array()[row]};
    auto& count_value{metadata.count_value()[row]};

    auto const name{diagnostics.strings().view(graph.name(id))};
    auto const ctx{std::format("Enum '{}'", name)};
    std::map<SignedMagnitude, EnumeratorId> aliases;

    std::size_t ordinal{};
    auto const& enumerators{semantic.enumerators};
    auto const helpers{enums.helpers[id]};
    auto const serialized{std::ranges::contains(helpers, LanguageKeyword::to_serialized_string) ||
                          std::ranges::contains(helpers, LanguageKeyword::try_parse_serialized)};
    std::set<StringId> serialized_names;

    if (values.empty()) {
        return diagnostics.add<DiagnosticKind::must_have_values>({}, ctx);
    }

    if (enum_array && count_name) {
        return diagnostics.add<DiagnosticKind::enum_array_count_sentinel>({}, name);
    }

    std::vector<StringId> group_names;

    for (auto const value : values) {
        auto const key{enumerators.name[value]};
        auto const code{enumerators.code[value]};
        auto const is_count{count_name && key == *count_name};
        if (is_count) {
            count_value = value;
        }

        if (std::ranges::contains(values.first(ordinal), key, [&](EnumeratorId prior) {
                return enumerators.name[prior];
            })) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, ctx, diagnostics.strings().view(key));
        }

        auto const spelling{diagnostics.strings().view(key)};
        if (enum_array && code != SignedMagnitude{ordinal}) {
            return diagnostics
                .add<DiagnosticKind::enum_array_enum_value_must_have_the_zero_based_contiguous>(
                    {}, name, spelling, ordinal);
        }

        if (auto display{enumerators.display_name[value]};
            display && diagnostics.strings().view(*display).empty()) {
            return diagnostics.add<DiagnosticKind::must_not_be_empty>(
                {}, std::format("{} value '{}' display name", ctx, spelling));
        }

        if (auto label{enumerators.serialized_name[value]}) {
            if (diagnostics.strings().view(*label).empty()) {
                return diagnostics.add<DiagnosticKind::must_not_be_empty>(
                    {}, std::format("{} value '{}' serialized name", ctx, spelling));
            }

            if (!serialized_names.insert(*label).second) {
                return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                    {}, ctx + " serialized names", diagnostics.strings().view(*label));
            }
        } else if (serialized && !is_count) {
            return diagnostics.add<DiagnosticKind::value_requires_a_serialized_name>(
                {}, ctx, spelling);
        }

        auto const groups{enumerators.groups[value]};
        auto const group_count{groups.size()};

        for (std::size_t index{}; index < group_count; ++index) {
            auto const group{groups[index]};

            if (std::ranges::contains(groups.first(index), group)) {
                return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                    {}, ctx + " enumerator groups", diagnostics.strings().view(group));
            }

            if (!std::ranges::contains(group_names, group)) {
                group_names.push_back(group);
            }
        }

        auto const [prior, inserted]{aliases.try_emplace(code, value)};
        if (!inserted && !std::ranges::is_permutation(groups, enumerators.groups[prior->second])) {
            return diagnostics.add<
                DiagnosticKind::aliases_with_the_same_numeric_value_must_have_identical_groups>(
                {}, ctx);
        }

        ++ordinal;
    }

    auto const count{values.size()};
    auto const unique_codes{aliases.size() == count};
    metadata.unique_codes()[row] = unique_codes;

    if (count_name) {
        if (!count_value.value) {
            return diagnostics.add<DiagnosticKind::count_does_not_name_an_enum_value>(
                {}, ctx, diagnostics.strings().view(*count_name));
        }

        if (values.back() != count_value) {
            return diagnostics.add<DiagnosticKind::count_must_be_the_final_enum_value>({}, ctx);
        }

        if (count == 1) {
            return diagnostics.add<DiagnosticKind::count_must_follow_at_least_one_value>({}, ctx);
        }
    }

    auto const minimum{aliases.begin()->first};
    auto const maximum{aliases.rbegin()->first};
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

    auto const first_group{enums.groups.num()};
    assert(group_names.size() <= UINT32_MAX - first_group);

    auto const non_count_values{enums.non_count_values(id)};
    auto& ordered_values{enums.group_ordered_values};
    auto& distinct_values{enums.group_distinct_values};

    for (auto const group : group_names) {
        auto const ordered_offset{ordered_values.size()};

        for (auto const value : non_count_values) {
            if (std::ranges::contains(enumerators.groups[value], group)) {
                ordered_values.push_back(value);
            }
        }

        auto const distinct_offset{distinct_values.size()};

        for (auto const& entry : aliases) {
            auto const value{entry.second};

            if (std::ranges::contains(enumerators.groups[value], group)) {
                distinct_values.push_back(value);
            }
        }

        assert(ordered_values.size() <= UINT32_MAX);
        assert(distinct_values.size() <= UINT32_MAX);

        ioj::IndexSpan const ordered{
            static_cast<std::uint32_t>(ordered_offset),
            static_cast<std::uint32_t>(ordered_values.size() - ordered_offset)};

        ioj::IndexSpan const distinct{
            static_cast<std::uint32_t>(distinct_offset),
            static_cast<std::uint32_t>(distinct_values.size() - distinct_offset)};

        enums.groups.add(group, ordered, distinct, std::nullopt);
    }

    ioj::IndexSpan const chunk{first_group, enums.groups.num() - first_group};
    metadata.groups()[row] = chunk;

    auto const groups{enums.groups.view(chunk.offset, chunk.count).resolve()};

    for (auto key : contiguous_groups) {
        auto const context{
            std::format("{} contiguous group '{}'", ctx, diagnostics.strings().view(key))};
        auto const found{std::ranges::find(group_names, key)};
        if (found == group_names.end()) {
            return diagnostics.add<DiagnosticKind::is_unknown>({}, context);
        }

        auto const g{static_cast<std::size_t>(found - group_names.begin())};
        auto& range{groups.ranges()[g]};
        if (range) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, ctx + " contiguous groups", diagnostics.strings().view(key));
        }

        if (groups.ordered()[g].is_empty()) {
            return diagnostics.add<DiagnosticKind::has_no_non_count_members>({}, context);
        }

        auto const distinct{groups.distinct()[g]};
        auto const members{std::span{distinct_values}.subspan(distinct.offset, distinct.count)};
        for (auto value : members) {
            if (value == count_value) {
                continue;
            }

            if (!range) {
                range = ioj::MinMax<EnumeratorId>{value, value};
                continue;
            }

            if (!consecutive(enumerators.code[range->max], enumerators.code[value])) {
                return diagnostics.add<DiagnosticKind::has_a_gap_in_its_numeric_values>({},
                                                                                        context);
            }

            range->max = value;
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

    if (count_value.value) {
        auto last{aliases.find(enumerators.code[values.back()])};
        if (last->second == count_value) {
            aliases.erase(last);
        }
    }

    auto const& [lo, first]{*aliases.begin()};
    auto const& [hi, last]{*aliases.rbegin()};
    metadata.first()[row] = first;
    metadata.last()[row] = last;

    if (!lo.negative && hi.magnitude - lo.magnitude == aliases.size() - 1) {
        metadata.contiguous()[row] = ioj::MinMax<std::uint64_t>{lo.magnitude, hi.magnitude};
    }

    return {};
}
}
