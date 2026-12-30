#pragma once

#include <ioj/ascii.h>
#include <ioj/files.h>
#include <ioj/paths.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>

#include <format>
#include <string>
#include <string_view>

namespace lispb {

inline auto path_extension(std::string_view path) noexcept -> std::string_view {
    auto const name{ioj::paths::filename(path)};
    auto const dot{name.rfind('.')};
    if (dot == std::string_view::npos || dot == 0 || name == "..") {
        return {};
    }

    return name.substr(dot);
}

inline auto output_path_key(Diagnostics& diagnostics, std::string_view path) noexcept
    -> ErrorOr<std::string> {
    ioj::FrameArray<char> buffer;
    auto const absolute{ioj::absolute_path(path, buffer)};
    if (!absolute) {
        auto const& error{absolute.error()};
        return err<ErrorOr<std::string>>(diagnostics.add<DiagnosticKind::CannotResolvePath>(
            {}, path, std::format("{} failed (Windows error {})", error.operation, error.code)));
    }

    std::string key{*absolute};
    for (auto& byte : key) {
        byte = byte == '\\' ? '/' : ioj::tolower(byte);
    }
    return key;
}

}
