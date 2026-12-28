#pragma once

#include <string>
#include <string_view>

namespace lispb {

auto pascal_case(std::string_view name) -> std::string;
auto snake_case(std::string_view name) -> std::string;

} // namespace lispb
