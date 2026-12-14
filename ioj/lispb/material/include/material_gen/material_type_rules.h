#pragma once

#include <lispb/language_keyword.h>

#include <cstddef>
#include <optional>

namespace material_synth {

auto component_count(lispb::LanguageKeyword type) -> std::size_t;
auto promote_value_types(lispb::LanguageKeyword left, lispb::LanguageKeyword right)
    -> std::optional<lispb::LanguageKeyword>;

}
