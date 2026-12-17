#include <lispb/schema/enum_domains.h>

#include <lispb/diagnostics.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <format>
#include <limits>
#include <set>
#include <string_view>
#include <utility>

namespace lispb::schema {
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

EnumDomains::EnumDomains(lispb::Declarations const& declarations)
    : declarations_{&declarations}
    , declarations_to_domains_(declarations.enums.name.size()) {}

auto EnumDomains::index(EnumDomainId const id) const -> std::uint32_t {
    assert(id.value != 0 && id.value <= values_.size());
    return id.value - 1;
}
auto EnumDomains::find(lispb::DeclarationHandle const declaration) const -> EnumDomainId {
    auto const row{declaration.index()};
    auto const id{declarations_to_domains_[row]};
    assert(id.value != 0);
    return id;
}
auto EnumDomains::values(EnumDomainId const id) const -> std::span<lispb::EnumeratorId const> {
    return declarations_->items(values_[index(id)]);
}
auto EnumDomains::code(EnumDomainId const id, std::size_t const ordinal) const
    -> std::optional<SignedMagnitude> {
    auto const row{index(id)};
    assert(ordinal < values_[row].size());
    return codes_[code_offsets_[row] + ordinal];
}

auto EnumDomains::contiguous_value_range(EnumDomainId const id) const
    -> std::optional<ioj::MinMax<std::uint64_t>> {
    return contiguous[id];
}
auto EnumDomains::append(Diagnostics& diagnostics, DeclarationHandle declaration) -> DiagnosticId {
    auto const& store{*declarations_};
    auto const source{declaration.index()};
    if (declarations_to_domains_[source].value != 0) {
        return {};
    }
    auto const row{static_cast<std::uint32_t>(values_.size())};
    auto const id{EnumDomainId{row + 1}};
    declarations_to_domains_[source] = id;
    values_.push_back(store.enums.values[source]);
    code_offsets_.push_back(static_cast<std::uint32_t>(codes_.size()));
    distinct_code_count.push_back(0);
    contiguous.emplace_back();
    largest.emplace_back();
    width.emplace_back();
    minimum_value.emplace_back();
    maximum_value.emplace_back();
    signedness.push_back(store.enums.signedness[source]);
    minimum_required_bits.emplace_back();
    count_value.push_back({});

    std::optional<SignedMagnitude> previous;
    bool has_prior_value{};
    auto& info{indices.emplace_back()};
    auto const name{store.strings().view(store.enums.name[source])};
    auto const ctx{std::format("Enum '{}'", name)};
    std::map<SignedMagnitude, EnumeratorId> aliases;
    std::map<SignedMagnitude, EnumeratorId> non_count;
    std::size_t ordinal{};
    auto const& enumerators{store.enumerators};
    auto const helpers{store.items(store.enums.helpers[source])};
    auto const serialized{std::ranges::contains(helpers, LanguageKeyword::to_serialized_string) ||
                          std::ranges::contains(helpers, LanguageKeyword::try_parse_serialized)};
    std::set<StringId> serialized_names;
    if (store.enums.enum_array[source] && store.enums.count[source]) {
        return diagnostics.add<DiagnosticKind::enum_array_count_sentinel>({}, name);
    }

    for (auto const value : values(id)) {
        std::optional<SignedMagnitude> code;
        if (auto const initializer{enumerators.initializer[value]}) {
            code = *initializer;
        } else if (!has_prior_value) {
            code = SignedMagnitude{};
        } else if (previous) {
            code = next_enum_code(*previous);
            if (!code) {
                overflowing_enumerators.try_emplace(id, enumerators.name[value]);
            }
        }
        has_prior_value = true;

        auto const is_count{store.enums.count[source] &&
                            enumerators.name[value] == *store.enums.count[source]};
        if (is_count) {
            count_value[row] = value;
        }
        auto const key{enumerators.name[value]};
        if (!info.by_name.emplace(key, ordinal).second) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, ctx, store.strings().view(key));
        }
        auto const spelling{store.strings().view(key)};
        if (store.enums.enum_array[source] &&
            (!code || code->negative || code->magnitude != ordinal)) {
            return diagnostics
                .add<DiagnosticKind::enum_array_enum_value_must_have_the_zero_based_contiguous>(
                    {}, name, spelling, ordinal);
        }
        if (auto display{enumerators.display_name[value]};
            display && store.strings().view(*display).empty()) {
            return diagnostics.add<DiagnosticKind::must_not_be_empty>(
                {}, std::format("{} value '{}' display name", ctx, spelling));
        }
        if (auto label{enumerators.serialized_name[value]}) {
            if (store.strings().view(*label).empty()) {
                return diagnostics.add<DiagnosticKind::must_not_be_empty>(
                    {}, std::format("{} value '{}' serialized name", ctx, spelling));
            }
            if (!serialized_names.insert(*label).second) {
                return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                    {}, ctx + " serialized names", store.strings().view(*label));
            }
        } else if (serialized && !is_count) {
            return diagnostics.add<DiagnosticKind::value_requires_a_serialized_name>(
                {}, ctx, spelling);
        }
        auto const groups{store.items(enumerators.groups[value])};
        for (auto group : groups) {
            auto it{std::ranges::find(info.groups, group, &EnumGroup::name)};
            auto& target{
                it == info.groups.end() ? info.groups.emplace_back(EnumGroup{.name = group}) : *it};
            if (!target.distinct.empty() && target.distinct.back() == ordinal) {
                return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                    {}, ctx + " enumerator groups", store.strings().view(group));
            }
            if (!is_count) {
                target.ordered.push_back(ordinal);
            }
            target.distinct.push_back(ordinal);
            if (!code) {
                target.known = 0;
            }
        }
        ++ordinal;
        if (code) {
            previous = code;
            auto const [prior, inserted]{aliases.try_emplace(*code, value)};
            if (!inserted && !std::ranges::is_permutation(
                                 groups, store.items(enumerators.groups[prior->second]))) {
                return diagnostics.add<
                    DiagnosticKind::aliases_with_the_same_numeric_value_must_have_identical_groups>(
                    {}, ctx);
            }
            if (!is_count) {
                non_count.try_emplace(*code, value);
                if (!enumerators.sentinel[value]) {
                    info.live.insert(*code);
                }
            }

            if (!minimum_value[row] || *code < *minimum_value[row]) {
                minimum_value[row] = code;
            }
            if (!maximum_value[row] || *maximum_value[row] < *code) {
                maximum_value[row] = code;
            }
        } else {
            previous.reset();
            info.known = 0;
        }
        codes_.push_back(code);
    }

    distinct_code_count[row] = aliases.size();
    auto const count{values(id).size()};
    if (store.enums.count[source]) {
        if (!count_value[id].value) {
            return diagnostics.add<DiagnosticKind::count_does_not_name_an_enum_value>(
                {}, ctx, store.strings().view(*store.enums.count[source]));
        }
        if (values(id).back() != count_value[id]) {
            return diagnostics.add<DiagnosticKind::count_must_be_the_final_enum_value>({}, ctx);
        }
        if (count == 1) {
            return diagnostics.add<DiagnosticKind::count_must_follow_at_least_one_value>({}, ctx);
        }
    }
    if (info.known && !non_count.empty()) {
        auto const& [lo, first]{*non_count.begin()};
        auto const& [hi, last]{*non_count.rbegin()};
        info.first = first;
        info.last = last;
        largest[id] = hi;
        if (!lo.negative && hi.magnitude - lo.magnitude == non_count.size() - 1) {
            contiguous[id] = ioj::MinMax<std::uint64_t>{lo.magnitude, hi.magnitude};
        }
    }
    if (!aliases.empty() && aliases.size() == count && !aliases.begin()->first.negative &&
        aliases.rbegin()->first.magnitude < count) {
        for (auto const& entry : aliases) {
            info.dense.push_back(entry.second);
        }
    }
    auto numeric = [&](auto n) { return *code(id, n); };
    for (auto& group : info.groups) {
        if (!group.known) {
            continue;
        }
        auto& members{group.distinct};
        std::ranges::stable_sort(members, {}, numeric);
        auto duplicates{std::ranges::unique(members, {}, numeric)};
        members.erase(duplicates.begin(), duplicates.end());
    }
    for (auto key : store.items(store.enums.contiguous_groups[source])) {
        auto const context{std::format("{} contiguous group '{}'", ctx, store.strings().view(key))};
        auto it{std::ranges::find(info.groups, key, &EnumGroup::name)};
        if (!info.known) {
            return diagnostics.add<DiagnosticKind::requires_resolved_numeric_codes>({}, context);
        }
        if (it == info.groups.end()) {
            return diagnostics.add<DiagnosticKind::is_unknown>({}, context);
        }
        if (info.ranges.contains(key)) {
            return diagnostics.add<DiagnosticKind::contains_duplicate_name>(
                {}, ctx + " contiguous groups", store.strings().view(key));
        }
        if (it->ordered.empty()) {
            return diagnostics.add<DiagnosticKind::has_no_non_count_members>({}, context);
        }
        auto const first{std::ranges::min(it->ordered, {}, numeric)};
        auto const last{std::ranges::max(it->ordered, {}, numeric)};
        auto const& members{it->distinct};
        auto previous{first};
        for (auto n : members) {
            if (values(id)[n] == count_value[id] || n == first) {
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
    if (info.known && minimum_value[row] && maximum_value[row]) {
        if (signedness[row] == EnumSignedness::unspecified) {
            signedness[row] =
                minimum_value[row]->negative ? EnumSignedness::signed_ : EnumSignedness::unsigned_;
        }
        auto const is_signed{signedness[row] == EnumSignedness::signed_};
        if (is_signed || !minimum_value[row]->negative) {
            minimum_required_bits[row] = lispb::minimum_packed_integer_bits(
                *minimum_value[row], *maximum_value[row], is_signed);
        }
    }
    if (store.enums.cpp_projection[source] ||
        store.enums.signedness[source] != schema::EnumSignedness::unspecified) {
        if (auto const overflow{overflowing_enumerators.find(id)};
            overflow != overflowing_enumerators.end()) {
            return diagnostics.add<DiagnosticKind::implicit_enumerator_overflow>(
                {}, ctx, overflow->second);
        }
        if (minimum_value[row] && !minimum_required_bits[row]) {
            auto const minimum{*minimum_value[row]};
            if (signedness[row] == schema::EnumSignedness::unsigned_ && minimum.negative) {
                return diagnostics
                    .add<DiagnosticKind::explicitly_unsigned_enum_domain_contains_negative_value>(
                        {}, ctx, minimum);
            }
            return diagnostics.add<DiagnosticKind::enum_domain_overflow>({}, ctx);
        }
    }
    if (store.enums.bit_width[source].has_value()) {
        if (minimum_required_bits[row].has_value() &&
            *minimum_required_bits[row] > store.enums.bit_width[source]->get()) {
            return diagnostics.add<DiagnosticKind::insufficient_enum_bit_width>(
                {}, name, *minimum_required_bits[row], store.enums.bit_width[source]->get());
        }
    }

    if (std::ranges::contains(helpers, lispb::LanguageKeyword::formatter) &&
        !std::ranges::contains(helpers, lispb::LanguageKeyword::to_string)) {
        return diagnostics.add<DiagnosticKind::enum_formatter_requires_the_to_string_helper>({},
                                                                                             name);
    }
    if (store.enums.values[source].empty()) {
        return diagnostics.add<DiagnosticKind::must_have_values>({}, ctx);
    }
    if (std::ranges::contains(helpers, lispb::LanguageKeyword::cycle_next) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::cycle_previous)) {
        if (aliases.size() != count) {
            return diagnostics
                .add<DiagnosticKind::enum_cycling_requires_real_values_with_known_unique_codes>(
                    {}, ctx);
        }
    }
    auto const has_string_lookup{
        std::ranges::contains(helpers, lispb::LanguageKeyword::to_string) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::to_display_string) ||
        std::ranges::contains(helpers, lispb::LanguageKeyword::to_serialized_string)};
    if (has_string_lookup && aliases.size() != count) {
        return diagnostics.add<DiagnosticKind::enum_string_conversions_require_known_unique_codes>(
            {}, name);
    }
    width[id] = store.enums.bit_width[source] ? std::optional{store.enums.bit_width[source]->get()}
                                              : minimum_required_bits[row];
    return {};
}
}
