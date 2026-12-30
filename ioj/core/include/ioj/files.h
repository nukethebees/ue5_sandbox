#pragma once

#include <ioj/frame_array.h>
#include <ioj/index_span.h>
#include <ioj/string_storage.h>

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

namespace ioj {
struct FileError {
    std::string_view operation;
    std::uint32_t code;
};

[[nodiscard]] auto is_missing(FileError error) noexcept -> bool;

struct FileHandleCloser {
    void operator()(void* handle) const noexcept;
};
using FileHandle = std::unique_ptr<void, FileHandleCloser>;

struct FileIdentity {
    std::uint64_t volume;
    std::array<std::uint8_t, 16> id;
    auto operator==(FileIdentity const&) const -> bool = default;
};

struct FileAttributes {
    [[nodiscard]] auto is_directory() const noexcept -> bool;
    [[nodiscard]] auto is_reparse_point() const noexcept -> bool;

    std::uint32_t flags;
};

enum class ReadSharing { ReadWrite, ReadDelete };

[[nodiscard]] auto file_attributes(std::string_view path) noexcept
    -> std::expected<FileAttributes, FileError>;
[[nodiscard]] auto open_directory(std::string_view path) noexcept
    -> std::expected<FileHandle, FileError>;
[[nodiscard]] auto open_file_for_read(std::string_view path,
                                      ReadSharing sharing = ReadSharing::ReadWrite) noexcept
    -> std::expected<FileHandle, FileError>;
[[nodiscard]] auto file_identity(FileHandle const& handle) noexcept
    -> std::expected<FileIdentity, FileError>;

// Returned views borrow output. Paths are NUL-terminated. File bytes have no terminator.
[[nodiscard]] auto absolute_path(std::string_view path, FrameArray<char>& output) noexcept
    -> std::expected<std::string_view, FileError>;
[[nodiscard]] auto temporary_directory(FrameArray<char>& output) noexcept
    -> std::expected<std::string_view, FileError>;
[[nodiscard]] auto final_path(FileHandle const& handle, FrameArray<char>& output) noexcept
    -> std::expected<std::string_view, FileError>;

[[nodiscard]] auto file_size(FileHandle const& handle) noexcept
    -> std::expected<std::uint32_t, FileError>;
[[nodiscard]] auto
    read_file(FileHandle const& handle, std::uint32_t size, FrameArray<char>& output) noexcept
    -> std::expected<std::string_view, FileError>;
[[nodiscard]] auto read_file(std::string_view path, FrameArray<char>& output) noexcept
    -> std::expected<std::string_view, FileError>;
[[nodiscard]] auto write_file(std::string_view path, std::string_view bytes) noexcept
    -> std::expected<void, FileError>;

struct DirectoryEntry {
    IndexSpan name;
    FileAttributes attributes;
};

[[nodiscard]] auto create_directory(std::string_view path) noexcept
    -> std::expected<void, FileError>;
[[nodiscard]] auto create_directories(std::string_view path) noexcept
    -> std::expected<void, FileError>;
[[nodiscard]] auto enumerate_directory(std::string_view path,
                                       StringStorage& names,
                                       FrameArray<DirectoryEntry>& entries) noexcept
    -> std::expected<void, FileError>;
[[nodiscard]] auto remove_file(std::string_view path) noexcept -> std::expected<void, FileError>;
[[nodiscard]] auto remove_tree(std::string_view path) noexcept -> std::expected<void, FileError>;

enum class Publication { Replace, WriteThrough, FlushAndWriteThrough };

// The temporary suffix is appended to the destination. Only a newly created file is owned.
[[nodiscard]] auto publish_file(std::string_view path,
                                std::string_view temporary_suffix,
                                std::string_view bytes,
                                Publication mode) noexcept -> std::expected<void, FileError>;
[[nodiscard]] auto write_text_file_atomically(std::string_view path, std::string_view text) noexcept
    -> std::expected<void, FileError>;
}
