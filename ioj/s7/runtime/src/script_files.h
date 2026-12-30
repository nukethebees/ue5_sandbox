#pragma once

#include <string_view>

namespace ioj::s7::detail {
[[nodiscard]] auto script_path_error(std::string_view path) noexcept -> std::string_view;
[[nodiscard]] auto within_root(std::string_view root, std::string_view candidate) noexcept -> bool;
}
