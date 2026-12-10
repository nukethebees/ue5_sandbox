#include <lispb/schema/declarations/declaration_schema.h>

#include <ioj/ascii.h>

#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/layout_kind.h>
#include <lispb/strings.h>

#include <cctype>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::codegen {
namespace {

auto soa_generated_cpp_names(Declarations const& declarations, DeclarationHandle schema)
    -> std::vector<StringId> {
    auto const& soas{declarations.soas};
    auto const row{soas.index(schema)};
    auto& strings{declarations.strings()};
    auto const scope{soa_namespace_name(strings.view(soas.name[row]))};
    std::vector<StringId> result{strings.intern(scope)};
    for (auto const name : {"Schema",
                            "Layout",
                            "CompactView",
                            "CompactConstView",
                            "Columns",
                            "Pointers",
                            "View",
                            "ConstView"}) {
        result.push_back(strings.intern(std::format("{}::{}", scope, name)));
    }
    if (!soas.layout_only[row]) {
        result.push_back(soas.name[row]);
    }
    if (soas.field_mask_name[row]) {
        result.push_back(*soas.field_mask_name[row]);
    }
    if (soas.field_enum_name[row]) {
        result.push_back(*soas.field_enum_name[row]);
    }
    return result;
}

} // namespace

auto snake_case_type_name(std::string_view const name, bool const strip_unreal_prefix)
    -> std::string {
    auto const begin{strip_unreal_prefix && name.size() > 1 && name.front() == 'E' &&
                             ioj::isupper(name[1])
                         ? std::size_t{1}
                         : std::size_t{0}};
    std::string result;
    for (auto index{begin}; index < name.size(); ++index) {
        auto const character{name[index]};
        auto const upper{ioj::isupper(character)};
        auto const previous_lower{index > begin && ioj::islower(name[index - 1])};
        auto const next_lower{index + 1 < name.size() && ioj::islower(name[index + 1])};
        if (upper && !result.empty() && (previous_lower || next_lower)) {
            result += '_';
        }
        result += ioj::tolower(character);
    }
    return result;
}

auto title_case_identifier(std::string_view const identifier) -> std::string {
    std::string result;
    result.reserve(identifier.size());
    bool capitalize{true};
    for (auto const character : identifier) {
        if (character == '_') {
            capitalize = true;
            continue;
        }
        result.push_back(
            capitalize ? static_cast<char>(std::toupper(static_cast<unsigned char>(character)))
                       : character);
        capitalize = false;
    }
    return result;
}

auto soa_namespace_name(std::string_view const name) -> std::string {
    std::string result;
    auto const count{name.size()};
    for (std::size_t index{}; index < count; ++index) {
        auto const character{name[index]};
        auto const previous_lower{index > 0 && ioj::islower(name[index - 1])};
        auto const next_lower{index + 1 < count && ioj::islower(name[index + 1])};
        auto const plural_suffix{index > 0 && ioj::isupper(name[index - 1]) && index + 2 == count &&
                                 name[index + 1] == 's'};
        if (ioj::isupper(character) && !result.empty() && result.back() != '_' &&
            (previous_lower || (next_lower && !plural_suffix))) {
            result += '_';
        }
        result += ioj::tolower(character);
    }
    return result;
}

auto declaration_name(Declarations const& declarations, DeclarationHandle declaration) -> StringId {
    auto name = [declaration](auto const& columns) {
        return columns.name[columns.index(declaration)];
    };
    switch (declaration.kind()) {
        case DeclarationKind::enumeration:
            return name(declarations.enums);
        case DeclarationKind::facade:
            return name(declarations.facades);
        case DeclarationKind::fixed_point:
            return name(declarations.fixed_points);
        case DeclarationKind::integer_scalar:
            return name(declarations.integer_scalars);
        case DeclarationKind::integer_varint:
            return name(declarations.integer_varints);
        case DeclarationKind::linear_quantized:
            return name(declarations.linear_quantizeds);
        case DeclarationKind::mini_float:
            return name(declarations.mini_floats);
        case DeclarationKind::optional_presence_bit:
            return name(declarations.optional_presence_bits);
        case DeclarationKind::optional_sentinel:
            return name(declarations.optional_sentinels);
        case DeclarationKind::record:
            return name(declarations.records);
        case DeclarationKind::soa:
            return name(declarations.soas);
        case DeclarationKind::union_type:
            return name(declarations.unions);
        case DeclarationKind::tagged_union:
            return name(declarations.tagged_unions);
    }
    std::unreachable();
}

auto generated_cpp_names(Declarations const& declarations, DeclarationHandle declaration)
    -> std::vector<StringId> {
    auto& strings{declarations.strings()};
    auto text = [&](auto id) { return std::string{strings.view(id)}; };
    auto const id{declaration_name(declarations, declaration)};
    auto const name{text(id)};
    auto const packed_names = [&]() -> std::vector<StringId> {
        return {
            id,
            strings.intern(std::format("detail::{}Base", name)),
            strings.intern(std::format("detail::{}_default_raw_value", soa_namespace_name(name)))};
    };
    switch (declaration.kind()) {
        case DeclarationKind::enumeration:
            return declarations.enums.cpp_projection[declaration]
                     ? std::vector<StringId>{id, strings.intern(name + "Underlying")}
                     : std::vector<StringId>{};
        case DeclarationKind::record:
            if (!declarations.records.cpp_projection[declaration]) {
                return {};
            }
            if (declarations.records.constraint_policy[declaration]) {
                return {id, strings.intern(name + "Value")};
            }
            if (declarations.records.layout[declaration] == LayoutKind::packed) {
                return packed_names();
            }
            return {id};
        case DeclarationKind::union_type:
            if (!declarations.unions.cpp_projection[declaration]) {
                return {};
            }
            return declarations.unions.layout[declaration] == LayoutKind::packed
                     ? packed_names()
                     : std::vector<StringId>{id};
        case DeclarationKind::tagged_union:
            return declarations.tagged_unions.cpp_projection[declaration] ? packed_names()
                                                                          : std::vector<StringId>{};
        case DeclarationKind::facade:
            return {id};
        case DeclarationKind::integer_scalar:
            return declarations.integer_scalars.cpp_projection[declaration]
                     ? packed_names()
                     : std::vector<StringId>{};
        case DeclarationKind::fixed_point:
            return declarations.fixed_points.cpp_projection[declaration] ? packed_names()
                                                                         : std::vector<StringId>{};
        case DeclarationKind::linear_quantized:
            return declarations.linear_quantizeds.cpp_projection[declaration]
                     ? packed_names()
                     : std::vector<StringId>{};
        case DeclarationKind::mini_float:
            return declarations.mini_floats.cpp_projection[declaration] ? packed_names()
                                                                        : std::vector<StringId>{};
        case DeclarationKind::optional_sentinel:
            return declarations.optional_sentinels.cpp_projection[declaration]
                     ? packed_names()
                     : std::vector<StringId>{};
        case DeclarationKind::optional_presence_bit:
            return declarations.optional_presence_bits.cpp_projection[declaration]
                     ? packed_names()
                     : std::vector<StringId>{};
        case DeclarationKind::soa:
            return soa_generated_cpp_names(declarations, declaration);
        default:
            return {};
    }
}

}
