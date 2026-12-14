#pragma once

#include <lispb/language_keyword.h>

#include <cstddef>
#include <string_view>

namespace material_synth {

auto valid_identifier(std::string_view value) -> bool;
auto component_count(lispb::LanguageKeyword type) -> std::size_t;
auto promote_value_types(lispb::LanguageKeyword left, lispb::LanguageKeyword right)
    -> lispb::LanguageKeyword;

}
