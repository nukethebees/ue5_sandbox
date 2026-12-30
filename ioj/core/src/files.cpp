#include <ioj/files.h>

#include <ioj/paths.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace ioj {
namespace {
auto last_error(std::string_view const operation) noexcept -> std::unexpected<FileError> {
    return std::unexpected{FileError{operation, GetLastError()}};
}

auto open_handle(std::string_view const path,
                 DWORD const access,
                 DWORD const sharing,
                 DWORD const creation,
                 DWORD const flags) noexcept -> std::expected<FileHandle, FileError> {
    FrameArray<char> name;
    auto const handle{CreateFileA(
        paths::concat(path, {}, name).data(), access, sharing, nullptr, creation, flags, nullptr)};
    if (handle == INVALID_HANDLE_VALUE) {
        return last_error("CreateFileA");
    }

    return FileHandle{handle};
}

template <typename Query>
auto query_path(FrameArray<char>& output, std::string_view const operation, Query query) noexcept
    -> std::expected<std::string_view, FileError> {
    DWORD capacity{MAX_PATH + 1};
    for (;;) {
        output.clear();
        output.set_num_uninitialised(capacity);
        auto const length{query(output.data(), capacity)};
        if (length == 0) {
            auto const error{last_error(operation)};
            output.clear();
            return error;
        }

        if (length < capacity) {
            output.set_num_uninitialised(length + 1);
            return std::string_view{output.data(), length};
        }

        if (length == std::numeric_limits<DWORD>::max()) {
            output.clear();
            return std::unexpected{FileError{operation, ERROR_FILENAME_EXCED_RANGE}};
        }

        capacity = length + 1;
    }
}

auto write_bytes(FileHandle const& handle, std::string_view bytes) noexcept
    -> std::expected<void, FileError> {
    while (!bytes.empty()) {
        auto const count{std::min<std::size_t>(bytes.size(), std::numeric_limits<DWORD>::max())};
        DWORD written{};
        if (!WriteFile(handle.get(), bytes.data(), static_cast<DWORD>(count), &written, nullptr)) {
            return last_error("WriteFile");
        }

        if (written == 0) {
            return std::unexpected{FileError{"WriteFile", ERROR_WRITE_FAULT}};
        }

        bytes.remove_prefix(written);
    }

    return {};
}

auto close_file(FileHandle handle) noexcept -> std::expected<void, FileError> {
    if (!CloseHandle(handle.release())) {
        return last_error("CloseHandle");
    }

    return {};
}
}

void FileHandleCloser::operator()(void* const handle) const noexcept {
    CloseHandle(handle);
}

auto is_missing(FileError const error) noexcept -> bool {
    return error.code == ERROR_FILE_NOT_FOUND || error.code == ERROR_PATH_NOT_FOUND;
}

auto FileAttributes::is_directory() const noexcept -> bool {
    return (flags & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

auto FileAttributes::is_reparse_point() const noexcept -> bool {
    return (flags & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

auto file_attributes(std::string_view const path) noexcept
    -> std::expected<FileAttributes, FileError> {
    FrameArray<char> name;
    auto const flags{GetFileAttributesA(paths::concat(path, {}, name).data())};
    if (flags == INVALID_FILE_ATTRIBUTES) {
        return last_error("GetFileAttributesA");
    }

    return FileAttributes{flags};
}

auto open_directory(std::string_view const path) noexcept -> std::expected<FileHandle, FileError> {
    auto handle{open_handle(path,
                            FILE_READ_ATTRIBUTES,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            OPEN_EXISTING,
                            FILE_FLAG_BACKUP_SEMANTICS)};
    if (!handle) {
        return handle;
    }

    FILE_BASIC_INFO info{};
    if (!GetFileInformationByHandleEx(handle->get(), FileBasicInfo, &info, sizeof(info))) {
        return last_error("GetFileInformationByHandleEx");
    }

    if (!FileAttributes{info.FileAttributes}.is_directory()) {
        return std::unexpected{FileError{"open_directory", ERROR_DIRECTORY}};
    }

    return handle;
}

auto open_file_for_read(std::string_view const path, ReadSharing const sharing) noexcept
    -> std::expected<FileHandle, FileError> {
    auto const share{sharing == ReadSharing::ReadDelete ? FILE_SHARE_DELETE : FILE_SHARE_WRITE};
    return open_handle(
        path, GENERIC_READ, FILE_SHARE_READ | share, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN);
}

auto file_identity(FileHandle const& handle) noexcept -> std::expected<FileIdentity, FileError> {
    FILE_ID_INFO info{};
    if (!GetFileInformationByHandleEx(handle.get(), FileIdInfo, &info, sizeof(info))) {
        return last_error("GetFileInformationByHandleEx");
    }

    return FileIdentity{info.VolumeSerialNumber, std::to_array(info.FileId.Identifier)};
}

auto absolute_path(std::string_view const path, FrameArray<char>& output) noexcept
    -> std::expected<std::string_view, FileError> {
    FrameArray<char> name;
    auto const input{paths::concat(path, {}, name)};
    return query_path(output, "GetFullPathNameA", [input](char* buffer, DWORD capacity) noexcept {
        return GetFullPathNameA(input.data(), capacity, buffer, nullptr);
    });
}

auto temporary_directory(FrameArray<char>& output) noexcept
    -> std::expected<std::string_view, FileError> {
    return query_path(output, "GetTempPathA", [](char* buffer, DWORD capacity) noexcept {
        return GetTempPathA(capacity, buffer);
    });
}

auto final_path(FileHandle const& handle, FrameArray<char>& output) noexcept
    -> std::expected<std::string_view, FileError> {
    auto path{query_path(
        output, "GetFinalPathNameByHandleA", [&handle](char* buffer, DWORD capacity) noexcept {
            return GetFinalPathNameByHandleA(
                handle.get(), buffer, capacity, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        })};
    if (!path) {
        return path;
    }

    constexpr std::string_view unc{R"(\\?\UNC\)"};
    constexpr std::string_view local{R"(\\?\)"};
    if (path->starts_with(unc)) {
        output[unc.size() - 2] = '\\';
        path->remove_prefix(unc.size() - 2);
    } else if (path->starts_with(local)) {
        path->remove_prefix(local.size());
    }

    return path;
}

auto file_size(FileHandle const& handle) noexcept -> std::expected<std::uint32_t, FileError> {
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(handle.get(), &size)) {
        return last_error("GetFileSizeEx");
    }

    if (!std::in_range<std::uint32_t>(size.QuadPart)) {
        return std::unexpected{FileError{"GetFileSizeEx", ERROR_FILE_TOO_LARGE}};
    }

    return static_cast<std::uint32_t>(size.QuadPart);
}

auto read_file(FileHandle const& handle,
               std::uint32_t const size,
               FrameArray<char>& output) noexcept -> std::expected<std::string_view, FileError> {
    output.clear();
    if (size == 0) {
        return std::string_view{};
    }

    output.set_num_uninitialised(size);
    DWORD offset{};
    while (offset < size) {
        DWORD count{};
        if (!ReadFile(handle.get(), output.data() + offset, size - offset, &count, nullptr)) {
            auto const error{last_error("ReadFile")};
            output.clear();
            return error;
        }

        if (count == 0) {
            output.clear();
            return std::unexpected{FileError{"ReadFile", ERROR_HANDLE_EOF}};
        }

        offset += count;
    }

    return std::string_view{output.data(), size};
}

auto read_file(std::string_view const path, FrameArray<char>& output) noexcept
    -> std::expected<std::string_view, FileError> {
    auto const handle{open_file_for_read(path)};
    if (!handle) {
        return std::unexpected{handle.error()};
    }

    auto const size{file_size(*handle)};
    if (!size) {
        return std::unexpected{size.error()};
    }

    return read_file(*handle, *size, output);
}

auto write_file(std::string_view const path, std::string_view const bytes) noexcept
    -> std::expected<void, FileError> {
    auto handle{open_handle(path,
                            GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE,
                            CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL)};
    if (!handle) {
        return std::unexpected{handle.error()};
    }

    if (auto result{write_bytes(*handle, bytes)}; !result) {
        return result;
    }

    return close_file(std::move(*handle));
}
}
