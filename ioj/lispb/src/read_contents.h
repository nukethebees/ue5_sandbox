#pragma once
#include <ioj/expected.h>

#include <lispb/diagnostics.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <filesystem>
#include <istream>
#include <string>
#include <system_error>
#include <utility>
namespace lispb {
inline auto read_contents(Diagnostics& diagnostics,
                          std::istream& input,
                          std::filesystem::path const& path) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;
    std::string text;
    std::array<char, 8192> buffer;
    for (;;) {
        errno = 0;
        input.read(buffer.data(), buffer.size());
        auto const read_error{errno};
        text.append(buffer.data(), static_cast<std::size_t>(input.gcount()));
        if (input.bad() || (input.fail() && !input.eof())) {
            auto const error{read_error ? std::error_code{read_error, std::generic_category()}
                                        : std::make_error_code(std::errc::io_error)};
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::cannot_read_file>(
                {}, path.string(), error.message()));
        }
        if (input.eof()) {
            return ioj::ok<Result>(std::move(text));
        }
    }
}
}
