#pragma once

#include <ioj/string_view.h>

#include <string>
#include <string_view>

namespace lispb {

auto pascal_case(std::string_view name) -> std::string;
auto pascal_case(ioj::StringView const& name) -> std::string;
auto snake_case(std::string_view name) -> std::string;
auto snake_case(ioj::StringView const& name) -> std::string;

} // namespace lispb
