#pragma once

#include <string_view>

namespace ioj::s7::detail {
void require_script_path(std::string_view path) noexcept;
[[nodiscard]] auto within_root(std::string_view root, std::string_view candidate) noexcept -> bool;
}
