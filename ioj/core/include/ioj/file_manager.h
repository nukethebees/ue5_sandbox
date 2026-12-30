#pragma once

#include <ioj/files.h>
#include <ioj/index.h>
#include <ioj/index_span.h>
#include <ioj/string_storage.h>
#include <ioj/virtual_array.h>

namespace ioj {
class FileManager;
using FileId = Index<FileManager>;

struct DirectoryEntries {
    FrameArray<FileId> ids;
    FrameArray<FileAttributes> attributes;
};

// IDs and views belong to this manager and survive subsequent registrations.
class FileManager {
  public:
    FileManager() = default;
    FileManager(FileManager const&) = delete;
    FileManager(FileManager&&) noexcept = default;
    auto operator=(FileManager const&) -> FileManager& = delete;
    auto operator=(FileManager&&) noexcept -> FileManager& = default;

    [[nodiscard]] auto register_path(std::string_view path) noexcept -> FileId;
    [[nodiscard]] auto path(FileId id) const noexcept -> std::string_view;
    [[nodiscard]] auto c_str(FileId id) const noexcept -> char const*;
    [[nodiscard]] auto size() const noexcept -> std::uint32_t;

    [[nodiscard]] auto attributes(FileId id) const noexcept
        -> std::expected<FileAttributes, FileError>;
    [[nodiscard]] auto read(FileId id,
                            FrameArray<char>& output,
                            std::uint32_t maximum_bytes = UINT32_MAX) const noexcept
        -> std::expected<std::string_view, FileError>;
    [[nodiscard]] auto write(FileId id, std::string_view bytes) const noexcept
        -> std::expected<void, FileError>;
    [[nodiscard]] auto open_directory(FileId id) const noexcept
        -> std::expected<FileHandle, FileError>;
    [[nodiscard]] auto open_read(FileId id,
                                 ReadSharing sharing = ReadSharing::ReadWrite) const noexcept
        -> std::expected<FileHandle, FileError>;
    [[nodiscard]] static auto read(FileHandle const& handle,
                                   FrameArray<char>& output,
                                   std::uint32_t maximum_bytes = UINT32_MAX) noexcept
        -> std::expected<std::string_view, FileError>;

    [[nodiscard]] auto create_directory(FileId id) const noexcept -> std::expected<void, FileError>;
    [[nodiscard]] auto create_directories(FileId id) noexcept -> std::expected<void, FileError>;
    [[nodiscard]] auto remove_file(FileId id) const noexcept -> std::expected<void, FileError>;
    [[nodiscard]] auto remove_tree(FileId id) noexcept -> std::expected<void, FileError>;
    [[nodiscard]] auto enumerate(FileId id, DirectoryEntries& entries) noexcept
        -> std::expected<void, FileError>;

  private:
    StringStorage names_;
    VirtualArray<IndexSpan> paths_;
};
}
