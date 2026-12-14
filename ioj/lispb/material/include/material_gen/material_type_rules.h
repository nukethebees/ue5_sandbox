#pragma once

#include <lispb/language_keyword.h>

#include <cstddef>
#include <optional>

namespace material_synth {

auto component_count(lispb::LanguageKeyword type) -> std::size_t;
auto numeric_type(std::size_t components) -> std::optional<lispb::LanguageKeyword>;
auto promote_value_types(lispb::LanguageKeyword left, lispb::LanguageKeyword right)
    -> std::optional<lispb::LanguageKeyword>;

}
