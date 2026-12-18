#include "schema_analysis.h"

#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <format>
#include <map>
#include <set>

namespace lispb {

auto SchemaAnalyzer::resolve_enum(TypeId id,
                                  std::optional<std::uint8_t> requested_width,
                                  std::optional<StringId> count_name,
                                  std::span<StringId const> contiguous_groups) -> DiagnosticId {
    auto& enums{graph.enums};
    auto const values{enums.values[id]};
    auto& info{enums.indices[id]};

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

    if (enums.enum_array[id] && count_name) {
        return diagnostics.add<DiagnosticKind::enum_array_count_sentinel>({}, name);
    }

    for (auto const value : values) {
        auto const key{enumerators.name[value]};
        auto const code{enumerators.code[value]};
        auto const is_count{count_name && key == *count_name};
        if (is_count) {
            enums.count_value[id] = value;
        }

        if (std::ranges::contains(values.first(ordinal), key, [&](EnumeratorId prior) {
                return enumerators.name[prior];
            })) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, ctx, diagnostics.strings().view(key));
        }

        auto const spelling{diagnostics.strings().view(key)};
        if (enums.enum_array[id] && code != SignedMagnitude{ordinal}) {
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

        for (auto group : groups) {
            auto it{std::ranges::find(info.groups, group, &EnumGroup::name)};
            auto& target{
                it == info.groups.end() ? info.groups.emplace_back(EnumGroup{.name = group}) : *it};
            if (!target.distinct.empty() && target.distinct.back() == ordinal) {
                return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                    {}, ctx + " enumerator groups", diagnostics.strings().view(group));
            }

            if (!is_count) {
                target.ordered.push_back(ordinal);
            }

            target.distinct.push_back(ordinal);
        }

        auto const [prior, inserted]{aliases.try_emplace(code, value)};
        if (!inserted && !std::ranges::is_permutation(groups, enumerators.groups[prior->second])) {
            return diagnostics.add<
                DiagnosticKind::aliases_with_the_same_numeric_value_must_have_identical_groups>(
                {}, ctx);
        }

        if (!is_count && !enumerators.sentinel[value]) {
            info.live.insert(code);
        }

        ++ordinal;
    }

    auto const count{values.size()};
    info.unique_codes = aliases.size() == count;

    if (count_name) {
        if (!enums.count_value[id].value) {
            return diagnostics.add<DiagnosticKind::count_does_not_name_an_enum_value>(
                {}, ctx, diagnostics.strings().view(*count_name));
        }

        if (values.back() != enums.count_value[id]) {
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

    enums.minimum_value[id] = minimum;
    enums.width[id] = requested_width.value_or(*required);

    if (info.unique_codes && !minimum.negative && maximum.magnitude < count) {
        for (auto const& entry : aliases) {
            info.dense.push_back(entry.second);
        }
    }

    auto numeric = [&](auto n) { return enumerators.code[values[n]]; };

    for (auto& group : info.groups) {
        auto& members{group.distinct};
        std::ranges::stable_sort(members, {}, numeric);
        auto duplicates{std::ranges::unique(members, {}, numeric)};
        members.erase(duplicates.begin(), duplicates.end());
    }

    for (auto key : contiguous_groups) {
        auto const context{
            std::format("{} contiguous group '{}'", ctx, diagnostics.strings().view(key))};
        auto it{std::ranges::find(info.groups, key, &EnumGroup::name)};
        if (it == info.groups.end()) {
            return diagnostics.add<DiagnosticKind::is_unknown>({}, context);
        }

        if (info.ranges.contains(key)) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, ctx + " contiguous groups", diagnostics.strings().view(key));
        }

        if (it->ordered.empty()) {
            return diagnostics.add<DiagnosticKind::has_no_non_count_members>({}, context);
        }

        auto const first{std::ranges::min(it->ordered, {}, numeric)};
        auto const last{std::ranges::max(it->ordered, {}, numeric)};
        auto const& members{it->distinct};
        auto previous{first};

        for (auto n : members) {
            if (values[n] == enums.count_value[id] || n == first) {
                continue;
            }

            if (!consecutive(numeric(previous), numeric(n))) {
                return diagnostics.add<DiagnosticKind::has_a_gap_in_its_numeric_values>({},
                                                                                        context);
            }

            previous = n;
        }

        info.ranges.emplace(key, ioj::MinMax<std::size_t>{first, last});
    }

    if (std::ranges::contains(helpers, lispb::LanguageKeyword::formatter) &&
        !std::ranges::contains(helpers, lispb::LanguageKeyword::to_string)) {
        return diagnostics.add<DiagnosticKind::enum_formatter_requires_the_to_string_helper>({},
                                                                                             name);
    }

    if (std::ranges::contains(helpers, lispb::LanguageKeyword::cycle_next) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::cycle_previous)) {
        if (!info.unique_codes) {
            return diagnostics
                .add<DiagnosticKind::enum_cycling_requires_real_values_with_known_unique_codes>(
                    {}, ctx);
        }
    }

    auto const has_string_lookup{
        std::ranges::contains(helpers, lispb::LanguageKeyword::to_string) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::to_display_string) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::to_serialized_string)};
    if (has_string_lookup && !info.unique_codes) {
        return diagnostics.add<DiagnosticKind::enum_string_conversions_require_known_unique_codes>(
            {}, name);
    }

    if (enums.count_value[id].value) {
        auto last{aliases.find(enumerators.code[values.back()])};
        if (last->second == enums.count_value[id]) {
            aliases.erase(last);
        }
    }

    auto const& [lo, first]{*aliases.begin()};
    auto const& [hi, last]{*aliases.rbegin()};
    info.first = first;
    info.last = last;
    enums.largest[id] = hi;

    if (!lo.negative && hi.magnitude - lo.magnitude == aliases.size() - 1) {
        enums.contiguous[id] = ioj::MinMax<std::uint64_t>{lo.magnitude, hi.magnitude};
    }

    return {};
}
}
