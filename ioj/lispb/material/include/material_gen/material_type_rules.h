#pragma once

#include <material_gen/ValueType.h>

#include <cstddef>
#include <string_view>

namespace material_synth {

auto valid_identifier(std::string_view value) -> bool;
auto is_numeric(ValueType type) -> bool;
auto component_count(ValueType type) -> std::size_t;
auto promote_value_types(ValueType left, ValueType right) -> ValueType;

}
