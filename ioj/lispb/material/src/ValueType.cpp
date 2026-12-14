#include <lispb/language_keyword.h>
#include <material_gen/material_type_rules.h>

#include <cstddef>

namespace material_synth {

auto promote_value_types(lispb::LanguageKeyword const left, lispb::LanguageKeyword const right)
    -> lispb::LanguageKeyword {
    if (!lispb::is_material_numeric_type(left) || !lispb::is_material_numeric_type(right)) {
        return lispb::LanguageKeyword::invalid;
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
    return lispb::LanguageKeyword::invalid;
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
