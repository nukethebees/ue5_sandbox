#include <lispb/language_keyword.h>
#include <material_gen/material_type_rules.h>

#include <array>
#include <cstddef>
#include <optional>

namespace material_synth {

auto numeric_type(std::size_t components) -> std::optional<lispb::LanguageKeyword> {
    static constexpr std::array types{lispb::LanguageKeyword::float_,
                                      lispb::LanguageKeyword::float2,
                                      lispb::LanguageKeyword::float3,
                                      lispb::LanguageKeyword::float4};
    if (components == 0 || components > types.size()) {
        return std::nullopt;
    }
    return types[components - 1];
}

auto promote_value_types(lispb::LanguageKeyword const left, lispb::LanguageKeyword const right)
    -> std::optional<lispb::LanguageKeyword> {
    if (!lispb::is_material_numeric_type(left) || !lispb::is_material_numeric_type(right)) {
        return std::nullopt;
    }
    if (left == right) {
        return left;
    }
    if (left == lispb::LanguageKeyword::float_) {
        return right;
    }
    if (right == lispb::LanguageKeyword::float_) {
        return left;
    }
    return std::nullopt;
}

auto component_count(lispb::LanguageKeyword const type) -> std::size_t {
    switch (type) {
        case lispb::LanguageKeyword::float_:
            return 1;
        case lispb::LanguageKeyword::float2:
            return 2;
        case lispb::LanguageKeyword::float3:
            return 3;
        case lispb::LanguageKeyword::float4:
            return 4;
        default:
            return 0;
    }
}

}
