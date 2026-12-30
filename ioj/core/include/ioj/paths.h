#pragma once

#include <ioj/frame_array.h>

#include <string_view>

namespace ioj::paths {
[[nodiscard]] auto parent(std::string_view path) noexcept -> std::string_view;
[[nodiscard]] auto filename(std::string_view path) noexcept -> std::string_view;

// Inputs must not reference output. The returned view excludes the trailing NUL.
[[nodiscard]] auto join(std::string_view directory,
                        std::string_view relative,
                        FrameArray<char>& output) noexcept -> std::string_view;
[[nodiscard]] auto concat(std::string_view path,
                          std::string_view suffix,
                          FrameArray<char>& output) noexcept -> std::string_view;
}
