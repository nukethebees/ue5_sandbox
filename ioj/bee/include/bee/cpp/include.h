#pragma once
#include <bee/cpp/include_style.h>

#include <string_view>
namespace bee::cpp {
auto include_is_system(std::string_view path, IncludeStyle style = IncludeStyle::inferred) -> bool;
}
