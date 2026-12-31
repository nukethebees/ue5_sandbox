#include <ioj/files.h>

#include <ioj/file_manager.h>
#include <ioj/paths.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <array>
#include <utility>

namespace ioj {
namespace {
auto last_error(std::string_view const operation) noexcept -> std::unexpected<FileError> {
    return std::unexpected{FileError{operation, GetLastError()}};
}

auto open_handle(char const* const path,
                 DWORD const access,
                 DWORD const sharing,
                 DWORD const creation,
                 DWORD const flags) noexcept -> std::expected<FileHandle, FileError> {
    auto const handle{CreateFileA(path, access, sharing, nullptr, creation, flags, nullptr)};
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
        output.resize_uninitialised(capacity);
        auto const length{query(output.data(), capacity)};
        if (length == 0) {
            auto const error{last_error(operation)};
            output.clear();
            return error;
        }

        if (length < capacity) {
            output.resize_uninitialised(length + 1);
            return std::string_view{output.data(), length};
        }

        capacity = length;
    }
}
}

void FileHandleCloser::operator()(void* const handle) const noexcept {
    CloseHandle(handle);
}

auto is_missing(FileError const error) noexcept -> bool {
    return error.code == ERROR_FILE_NOT_FOUND || error.code == ERROR_PATH_NOT_FOUND;
}

namespace {
auto packed_attributes(DWORD flags) noexcept -> FileAttributes {
    return FileAttributes{(flags & FILE_ATTRIBUTE_DIRECTORY) != 0,
                          (flags & FILE_ATTRIBUTE_REPARSE_POINT) != 0};
}
}

auto FileManager::attributes(FileId id) const noexcept -> std::expected<FileAttributes, FileError> {
    auto const flags{GetFileAttributesA(c_str(id))};
    if (flags == INVALID_FILE_ATTRIBUTES) {
        return last_error("GetFileAttributesA");
    }

    return packed_attributes(flags);
}

auto FileManager::open_directory(FileId id) const noexcept -> std::expected<FileHandle, FileError> {
    auto handle{open_handle(c_str(id),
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

    if (!packed_attributes(info.FileAttributes).directory()) {
        return std::unexpected{FileError{"open_directory", ERROR_DIRECTORY}};
    }

    return handle;
}

auto FileManager::open_read(FileId id, ReadSharing sharing) const noexcept
    -> std::expected<FileHandle, FileError> {
    auto const share{sharing == ReadSharing::ReadDelete ? FILE_SHARE_DELETE : FILE_SHARE_WRITE};
    return open_handle(
        c_str(id), GENERIC_READ, FILE_SHARE_READ | share, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN);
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

    FrameArray<char> expanded;
    auto const result{query_path(
        expanded, "ExpandEnvironmentStringsA", [input](char* buffer, DWORD capacity) noexcept {
            auto const length{ExpandEnvironmentStringsA(input.data(), buffer, capacity)};
            return length != 0 && length <= capacity ? length - 1 : length;
        })};

    if (!result) {
        return std::unexpected{result.error()};
    }

    return query_path(
        output, "GetFullPathNameA", [&expanded](char* buffer, DWORD capacity) noexcept {
            return GetFullPathNameA(expanded.data(), capacity, buffer, nullptr);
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

auto FileManager::read(FileHandle const& handle,
                       FrameArray<char>& output,
                       std::uint32_t maximum_bytes) noexcept
    -> std::expected<std::string_view, FileError> {
    output.clear();
    DWORD high{};
    auto const length{GetFileSize(handle.get(), &high)};
    if (length == INVALID_FILE_SIZE && GetLastError() != NO_ERROR) {
        return last_error("GetFileSize");
    }

    if (high != 0 || length > maximum_bytes) {
        return std::unexpected{FileError{"GetFileSize", ERROR_FILE_TOO_LARGE}};
    }

    if (length == 0) {
        return std::string_view{};
    }

    output.resize_uninitialised(length);
    DWORD count{};
    if (!ReadFile(handle.get(), output.data(), length, &count, nullptr)) {
        auto const error{last_error("ReadFile")};
        output.clear();
        return error;
    }
    if (count != length) {
        output.clear();
        return std::unexpected{FileError{"ReadFile", ERROR_HANDLE_EOF}};
    }
    return std::string_view{output.data(), count};
}

auto FileManager::read(FileId id,
                       FrameArray<char>& output,
                       std::uint32_t maximum_bytes) const noexcept
    -> std::expected<std::string_view, FileError> {
    auto const handle{open_read(id)};
    if (!handle) {
        return std::unexpected{handle.error()};
    }

    return read(*handle, output, maximum_bytes);
}

auto FileManager::write(FileId id, std::string_view bytes) const noexcept
    -> std::expected<void, FileError> {
    if (!std::in_range<DWORD>(bytes.size())) {
        return std::unexpected{FileError{"WriteFile", ERROR_FILE_TOO_LARGE}};
    }
    auto handle{open_handle(c_str(id),
                            GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE,
                            CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL)};
    if (!handle) {
        return std::unexpected{handle.error()};
    }

    DWORD written{};
    if (!bytes.empty() &&
        !WriteFile(
            handle->get(), bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)) {
        return last_error("WriteFile");
    }
    if (written != bytes.size()) {
        return std::unexpected{FileError{"WriteFile", ERROR_WRITE_FAULT}};
    }
    return {};
}

auto FileManager::create_directory(FileId id) const noexcept -> std::expected<void, FileError> {
    if (!CreateDirectoryA(c_str(id), nullptr)) {
        return last_error("CreateDirectoryA");
    }

    return {};
}

auto FileManager::create_directories(FileId id) noexcept -> std::expected<void, FileError> {
    auto result{create_directory(id)};
    if (!result && result.error().code == ERROR_PATH_NOT_FOUND) {
        auto const parent{paths::parent(path(id))};
        if (parent.empty() || parent == path(id)) {
            return result;
        }

        if (auto created{create_directories(register_path(parent))}; !created) {
            return created;
        }

        result = create_directory(id);
    }

    if (!result && result.error().code == ERROR_ALREADY_EXISTS) {
        auto const attributes{this->attributes(id)};
        if (!attributes) {
            return std::unexpected{attributes.error()};
        }

        if (attributes->directory()) {
            return {};
        }
    }

    return result;
}

auto FileManager::enumerate(FileId id, DirectoryEntries& entries) noexcept
    -> std::expected<void, FileError> {
    entries.ids.clear();
    entries.attributes.clear();
    auto const directory{path(id)};
    FrameArray<char> pattern;
    WIN32_FIND_DATAA data{};
    auto const search{FindFirstFileA(paths::join(directory, "*", pattern).data(), &data)};
    if (search == INVALID_HANDLE_VALUE) {
        auto const code{GetLastError()};
        if (code == ERROR_FILE_NOT_FOUND) {
            return {};
        }

        return std::unexpected{FileError{"FindFirstFileA", code}};
    }

    FrameArray<char> child;
    do {
        std::string_view const name{data.cFileName};
        if (name != "." && name != "..") {
            entries.ids.push_back(register_path(paths::join(directory, name, child)));
            entries.attributes.push_back(packed_attributes(data.dwFileAttributes));
        }
    } while (FindNextFileA(search, &data));

    auto const code{GetLastError()};
    FindClose(search);

    if (code != ERROR_NO_MORE_FILES) {
        return std::unexpected{FileError{"FindNextFileA", code}};
    }

    return {};
}

auto FileManager::remove_file(FileId id) const noexcept -> std::expected<void, FileError> {
    if (!DeleteFileA(c_str(id))) {
        FileError const error{"DeleteFileA", GetLastError()};
        if (!is_missing(error)) {
            return std::unexpected{error};
        }
    }

    return {};
}

namespace {
auto remove_entry(FileManager& files, FileId id, FileAttributes attributes) noexcept
    -> std::expected<void, FileError> {
    auto const path{files.c_str(id)};
    if (!attributes.directory()) {
        return files.remove_file(id);
    }

    if (!attributes.reparse_point()) {
        DirectoryEntries entries;
        if (auto result{files.enumerate(id, entries)}; !result) {
            if (is_missing(result.error())) {
                return {};
            }
            return result;
        }

        auto const count{entries.ids.size()};
        for (std::uint32_t i{}; i < count; ++i) {
            if (auto result{remove_entry(files, entries.ids[i], entries.attributes[i])}; !result) {
                return result;
            }
        }
    }

    if (!RemoveDirectoryA(path)) {
        FileError const error{"RemoveDirectoryA", GetLastError()};
        if (!is_missing(error)) {
            return std::unexpected{error};
        }
    }

    return {};
}
}

auto FileManager::remove_tree(FileId id) noexcept -> std::expected<void, FileError> {
    auto const name{path(id)};
    auto const status{attributes(id)};

    if (!status) {
        if (is_missing(status.error())) {
            return {};
        }
        return std::unexpected{status.error()};
    }

    return remove_entry(*this, id, *status);
}
}
