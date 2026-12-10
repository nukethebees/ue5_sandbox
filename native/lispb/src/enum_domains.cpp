#include <lispb/schema/enum_domains.h>

#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_kind.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <format>
#include <limits>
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

EnumDomains::EnumDomains(codegen::Declarations const& declarations)
    : declarations_{&declarations}
    , declarations_to_domains_(declarations.enums.name.size()) {}

auto EnumDomains::index(EnumDomainId const id) const -> std::uint32_t {
    assert(id.value != 0 && id.value <= values_.size());
    return id.value - 1;
}
auto EnumDomains::find(codegen::DeclarationHandle const declaration) const -> EnumDomainId {
    auto const row{declarations_->enums.index(declaration)};
    auto const id{declarations_to_domains_[row]};
    assert(id.value != 0);
    return id;
}
auto EnumDomains::values(EnumDomainId const id) const -> std::span<codegen::EnumeratorId const> {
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
    auto const enumerators{values(id)};
    auto const count{count_value[index(id)]};
    std::vector<std::uint64_t> codes;
    codes.reserve(enumerators.size());
    auto const size{enumerators.size()};
    for (std::size_t ordinal{}; ordinal < size; ++ordinal) {
        if (enumerators[ordinal] == count) {
            continue;
        }
        auto const value{code(id, ordinal)};
        if (!value || value->negative) {
            return std::nullopt;
        }
        codes.push_back(value->magnitude);
    }
    if (codes.empty()) {
        return std::nullopt;
    }
    std::ranges::sort(codes);
    auto const last{std::unique(codes.begin(), codes.end())};
    auto const distinct{static_cast<std::uint64_t>(last - codes.begin())};
    auto const maximum{*(last - 1)};
    if (maximum - codes.front() != distinct - 1) {
        return std::nullopt;
    }
    return ioj::MinMax<std::uint64_t>{codes.front(), maximum};
}
auto EnumDomains::append(codegen::DeclarationHandle const declaration) -> EnumDomainId {
    auto const& store{*declarations_};
    auto const source{store.enums.index(declaration)};
    if (declarations_to_domains_[source].value != 0) {
        return declarations_to_domains_[source];
    }
    auto const row{static_cast<std::uint32_t>(values_.size())};
    auto const id{EnumDomainId{row + 1}};
    declarations_to_domains_[source] = id;
    values_.push_back(store.enums.values[source]);
    code_offsets_.push_back(static_cast<std::uint32_t>(codes_.size()));
    distinct_code_count.push_back(0);
    minimum_value.emplace_back();
    maximum_value.emplace_back();
    signedness.push_back(store.enums.signedness[source]);
    minimum_required_bits.emplace_back();
    count_value.push_back({});
    std::string error;
    std::optional<SignedMagnitude> previous;
    bool has_prior_value{};
    bool all_codes_known{true};
    std::vector<SignedMagnitude> distinct_codes;
    distinct_codes.reserve(values(id).size());
    auto const& enumerators{store.enumerators};
    auto const& strings{store.strings()};

    for (auto const value : values(id)) {
        auto const value_row{enumerators.index(value)};
        std::optional<SignedMagnitude> code;
        if (auto const initializer{enumerators.initializer[value_row]}) {
            code = *initializer;
        } else if (!has_prior_value) {
            code = SignedMagnitude{};
        } else if (previous) {
            code = next_enum_code(*previous);
            if (!code && error.empty()) {
                error = std::format("Implicit value for enumerator '{}' overflows the supported "
                                    "64-bit analysis range.",
                                    strings.view(enumerators.name[value]));
            }
        }
        has_prior_value = true;

        auto const is_count{store.enums.count[source] &&
                            enumerators.name[value_row] == *store.enums.count[source]};
        if (is_count) {
            count_value[row] = value;
        }
        if (code) {
            previous = code;
            distinct_codes.push_back(*code);
            if (!minimum_value[row] || *code < *minimum_value[row]) {
                minimum_value[row] = code;
            }
            if (!maximum_value[row] || *maximum_value[row] < *code) {
                maximum_value[row] = code;
            }
        } else {
            previous.reset();
            all_codes_known = false;
        }
        codes_.push_back(code);
    }

    std::ranges::sort(distinct_codes);
    distinct_code_count[row] = static_cast<std::uint64_t>(
        std::unique(distinct_codes.begin(), distinct_codes.end()) - distinct_codes.begin());
    if (all_codes_known && minimum_value[row] && maximum_value[row]) {
        if (signedness[row] == EnumSignedness::unspecified) {
            signedness[row] =
                minimum_value[row]->negative ? EnumSignedness::signed_ : EnumSignedness::unsigned_;
        }
        auto const is_signed{signedness[row] == EnumSignedness::signed_};
        if (!is_signed && minimum_value[row]->negative) {
            error = std::format("Explicitly unsigned enum domain contains negative value {}.",
                                lispb::to_string(*minimum_value[row]));
        } else {
            minimum_required_bits[row] = codegen::minimum_packed_integer_bits(
                *minimum_value[row], *maximum_value[row], is_signed);
            if (!minimum_required_bits[row]) {
                error = "Enum value domain does not fit its signedness within the supported 64-bit "
                        "analysis range.";
            }
        }
    }
    if (!error.empty()) {
        errors.emplace(id, std::move(error));
    }
    return id;
}

auto analyze_enum_domains(codegen::Manifest const& manifest) -> EnumDomains {
    EnumDomains domains{manifest.declarations};
    auto const& store{manifest.declarations};
    for (auto const module : manifest.modules) {
        if (module.kind() != codegen::ModuleKind::normal) {
            continue;
        }
        for (auto const declaration : store.expanded_declarations(module)) {
            if (declaration.kind() == codegen::DeclarationKind::enumeration) {
                domains.append(declaration);
            }
        }
    }
    return domains;
}

}
