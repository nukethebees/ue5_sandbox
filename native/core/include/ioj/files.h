#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

namespace ioj {
enum class FileReadErrorCode : std::uint8_t { OpenFailed, ReadFailed };
struct FileReadError {
    FileReadErrorCode code{};
    std::filesystem::path source_path{};
    std::error_code system_error{};
};

using FileReadResult = std::expected<std::string, FileReadError>;

// Read all bytes without newline or encoding conversion. An empty file succeeds.
[[nodiscard]] auto read_file(std::filesystem::path const& path) -> FileReadResult;
[[nodiscard]] auto write_text_file_atomically(std::filesystem::path const& path,
                                              std::string_view text)
    -> std::expected<void, std::string>;
// Convert the native filesystem encoding explicitly; never use the Windows ANSI code page.
[[nodiscard]] auto path_to_utf8(std::filesystem::path const& path) -> std::string;
}
