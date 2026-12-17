#include "schema_analysis.h"

#include <lispb/diagnostics.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <format>
#include <limits>
#include <set>
#include <string_view>
#include <utility>

namespace lispb {
namespace {

auto next_enum_code(SignedMagnitude const value) -> std::optional<SignedMagnitude> {
    if (value.negative) {
        return SignedMagnitude::from_parts(true, value.magnitude - 1);
    }

    if (value.magnitude == (std::numeric_limits<std::uint64_t>::max)()) {
        return std::nullopt;
    }

    return SignedMagnitude{value.magnitude + 1};
}

} // namespace

auto SchemaAnalyzer::resolve_enum(TypeId id,
                                  std::optional<StringId> count_name,
                                  std::span<StringId const> contiguous_groups) -> DiagnosticId {
    auto& enums{graph.enums};
    auto const values{enums.values[id]};
    auto& info{enums.indices[id]};
    info.codes.reserve(values.size());
    std::optional<std::uint8_t> minimum_required_bits;
    std::optional<StringId> overflow;

    std::optional<SignedMagnitude> previous;

    auto const name{diagnostics.strings().view(graph.name(id))};
    auto const ctx{std::format("Enum '{}'", name)};
    std::map<SignedMagnitude, EnumeratorId> aliases;

    std::size_t ordinal{};
    auto const& enumerators{graph.enumerators};
    auto const helpers{enums.helpers[id]};
    auto const serialized{std::ranges::contains(helpers, LanguageKeyword::to_serialized_string) ||
                          std::ranges::contains(helpers, LanguageKeyword::try_parse_serialized)};
    std::set<StringId> serialized_names;

    if (enums.enum_array[id] && count_name) {
        return diagnostics.add<DiagnosticKind::enum_array_count_sentinel>({}, name);
    }

    for (auto const value : values) {
        std::optional<SignedMagnitude> code;
        if (auto const initializer{enumerators.initializer[value]}) {
            code = *initializer;
        } else if (ordinal == 0) {
            code = SignedMagnitude{};
        } else if (previous) {
            code = next_enum_code(*previous);
            if (!code) {
                if (!overflow) {
                    overflow = enumerators.name[value];
                }
            }
        }

        auto const is_count{count_name && enumerators.name[value] == *count_name};
        if (is_count) {
            enums.count_value[id] = value;
        }

        auto const key{enumerators.name[value]};
        if (!info.by_name.emplace(key, ordinal).second) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, ctx, diagnostics.strings().view(key));
        }

        auto const spelling{diagnostics.strings().view(key)};
        if (enums.enum_array[id] && (!code || code->negative || code->magnitude != ordinal)) {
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
            if (!code) {
                target.known = 0;
            }
        }

        info.live_ordinals.push_back(!is_count && !enumerators.sentinel[value]);
        ++ordinal;

        if (code) {
            previous = code;
            auto const [prior, inserted]{aliases.try_emplace(*code, value)};
            if (!inserted &&
                !std::ranges::is_permutation(groups, enumerators.groups[prior->second])) {
                return diagnostics.add<
                    DiagnosticKind::aliases_with_the_same_numeric_value_must_have_identical_groups>(
                    {}, ctx);
            }

            if (info.live_ordinals.back()) {
                info.live.insert(*code);
            }
        } else {
            previous.reset();
            info.known = 0;
        }

        info.codes.push_back(code);
    }

    if (!aliases.empty()) {
        enums.minimum_value[id] = aliases.begin()->first;
    }

    auto const count{values.size()};
    info.unique_codes = aliases.size() == count;
    info.nonnegative = !aliases.empty() && !aliases.begin()->first.negative;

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

    if (info.unique_codes && info.nonnegative && aliases.rbegin()->first.magnitude < count) {
        for (auto const& entry : aliases) {
            info.dense.push_back(entry.second);
        }
    }

    auto numeric = [&](auto n) { return *info.codes[n]; };

    for (auto& group : info.groups) {
        if (!group.known) {
            continue;
        }

        auto& members{group.distinct};
        std::ranges::stable_sort(members, {}, numeric);
        auto duplicates{std::ranges::unique(members, {}, numeric)};
        members.erase(duplicates.begin(), duplicates.end());
    }

    for (auto key : contiguous_groups) {
        auto const context{
            std::format("{} contiguous group '{}'", ctx, diagnostics.strings().view(key))};
        auto it{std::ranges::find(info.groups, key, &EnumGroup::name)};
        if (!info.known) {
            return diagnostics.add<DiagnosticKind::requires_resolved_numeric_codes>({}, context);
        }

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

    if (info.known && enums.minimum_value[id]) {
        if (enums.signedness[id] == EnumSignedness::unspecified) {
            enums.signedness[id] = enums.minimum_value[id]->negative ? EnumSignedness::signed_
                                                                     : EnumSignedness::unsigned_;
        }

        auto const is_signed{enums.signedness[id] == EnumSignedness::signed_};
        if (is_signed || !enums.minimum_value[id]->negative) {
            minimum_required_bits = lispb::minimum_packed_integer_bits(
                *enums.minimum_value[id], aliases.rbegin()->first, is_signed);
        }
    }

    {
        if (overflow) {
            return diagnostics.add<DiagnosticKind::implicit_enumerator_overflow>(
                {}, ctx, *overflow);
        }

        if (enums.minimum_value[id] && !minimum_required_bits) {
            auto const minimum{*enums.minimum_value[id]};
            if (enums.signedness[id] == EnumSignedness::unsigned_ && minimum.negative) {
                return diagnostics
                    .add<DiagnosticKind::explicitly_unsigned_enum_domain_contains_negative_value>(
                        {}, ctx, minimum);
            }

            return diagnostics.add<DiagnosticKind::enum_domain_overflow>({}, ctx);
        }
    }

    auto& bits{enums.width[id]};
    if (!bits) {
        bits = minimum_required_bits;
    } else if (minimum_required_bits && *minimum_required_bits > *bits) {
        return diagnostics.add<DiagnosticKind::insufficient_enum_bit_width>(
            {}, name, *minimum_required_bits, *bits);
    }

    if (std::ranges::contains(helpers, lispb::LanguageKeyword::formatter) &&
        !std::ranges::contains(helpers, lispb::LanguageKeyword::to_string)) {
        return diagnostics.add<DiagnosticKind::enum_formatter_requires_the_to_string_helper>({},
                                                                                             name);
    }

    if (values.empty()) {
        return diagnostics.add<DiagnosticKind::must_have_values>({}, ctx);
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

    if (info.known && enums.count_value[id].value) {
        auto last{aliases.find(*info.codes.back())};
        if (last->second == enums.count_value[id]) {
            aliases.erase(last);
        }
    }

    if (info.known && !aliases.empty()) {
        auto const& [lo, first]{*aliases.begin()};
        auto const& [hi, last]{*aliases.rbegin()};
        info.first = first;
        info.last = last;
        enums.largest[id] = hi;

        if (!lo.negative && hi.magnitude - lo.magnitude == aliases.size() - 1) {
            enums.contiguous[id] = ioj::MinMax<std::uint64_t>{lo.magnitude, hi.magnitude};
        }
    }

    return {};
}
}
