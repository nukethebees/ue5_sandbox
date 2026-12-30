#include <ioj/files.h>

#include <ioj/paths.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <limits>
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
    FrameArray<char> name;
    auto handle{open_handle(paths::concat(path, {}, name).data(),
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
    FrameArray<char> name;
    return open_handle(paths::concat(path, {}, name).data(),
                       GENERIC_READ,
                       FILE_SHARE_READ | share,
                       OPEN_EXISTING,
                       FILE_FLAG_SEQUENTIAL_SCAN);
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
    FrameArray<char> name;
    auto handle{open_handle(paths::concat(path, {}, name).data(),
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

auto create_directory(std::string_view const path) noexcept -> std::expected<void, FileError> {
    FrameArray<char> name;
    if (!CreateDirectoryA(paths::concat(path, {}, name).data(), nullptr)) {
        return last_error("CreateDirectoryA");
    }

    return {};
}

auto create_directories(std::string_view const path) noexcept -> std::expected<void, FileError> {
    auto result{create_directory(path)};
    if (!result && result.error().code == ERROR_PATH_NOT_FOUND) {
        auto const parent{paths::parent(path)};
        if (parent.empty() || parent == path) {
            return result;
        }

        if (auto created{create_directories(parent)}; !created) {
            return created;
        }

        result = create_directory(path);
    }

    if (!result && result.error().code == ERROR_ALREADY_EXISTS) {
        auto const attributes{file_attributes(path)};
        if (!attributes) {
            return std::unexpected{attributes.error()};
        }

        if (attributes->is_directory()) {
            return {};
        }
    }

    return result;
}

auto enumerate_directory(std::string_view const path,
                         StringStorage& names,
                         FrameArray<DirectoryEntry>& entries) noexcept
    -> std::expected<void, FileError> {
    FrameArray<char> pattern;
    WIN32_FIND_DATAA data{};
    auto const search{FindFirstFileA(paths::join(path, "*", pattern).data(), &data)};
    if (search == INVALID_HANDLE_VALUE) {
        auto const code{GetLastError()};
        if (code == ERROR_FILE_NOT_FOUND) {
            return {};
        }

        return std::unexpected{FileError{"FindFirstFileA", code}};
    }

    do {
        std::string_view const name{data.cFileName};
        if (name != "." && name != "..") {
            entries.add(DirectoryEntry{names.append(name), FileAttributes{data.dwFileAttributes}});
        }
    } while (FindNextFileA(search, &data));

    auto const code{GetLastError()};
    if (!FindClose(search) && code == ERROR_NO_MORE_FILES) {
        return last_error("FindClose");
    }

    if (code != ERROR_NO_MORE_FILES) {
        return std::unexpected{FileError{"FindNextFileA", code}};
    }

    return {};
}

namespace {
auto delete_file(char const* const path) noexcept -> std::expected<void, FileError> {
    if (!DeleteFileA(path)) {
        FileError const error{"DeleteFileA", GetLastError()};
        if (!is_missing(error)) {
            return std::unexpected{error};
        }
    }

    return {};
}

auto remove_entry(char const* const path,
                  FileAttributes const attributes,
                  StringStorage& names) noexcept -> std::expected<void, FileError> {
    if (!attributes.is_directory()) {
        return delete_file(path);
    }

    if (!attributes.is_reparse_point()) {
        FrameArray<DirectoryEntry> entries;
        if (auto result{enumerate_directory(path, names, entries)}; !result) {
            if (is_missing(result.error())) {
                return {};
            }
            return result;
        }

        FrameArray<char> child;
        for (auto const& entry : entries.view()) {
            auto const child_path{paths::join(path, names.view(entry.name), child)};
            if (auto result{remove_entry(child_path.data(), entry.attributes, names)}; !result) {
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

auto remove_file(std::string_view const path) noexcept -> std::expected<void, FileError> {
    FrameArray<char> name;
    return delete_file(paths::concat(path, {}, name).data());
}

auto remove_tree(std::string_view path) noexcept -> std::expected<void, FileError> {
    if (path.ends_with('/') || path.ends_with('\\')) {
        path = paths::parent(path);
    }

    auto const attributes{file_attributes(path)};
    if (!attributes) {
        if (is_missing(attributes.error())) {
            return {};
        }
        return std::unexpected{attributes.error()};
    }

    FrameArray<char> name;
    StringStorage names;
    return remove_entry(paths::concat(path, {}, name).data(), *attributes, names);
}

namespace {
auto finish_publication(FileHandle handle,
                        char const* const temporary,
                        char const* const destination,
                        std::string_view const bytes,
                        Publication const mode) noexcept -> std::expected<void, FileError> {
    if (auto result{write_bytes(handle, bytes)}; !result) {
        return result;
    }

    if (mode == Publication::FlushAndWriteThrough && !FlushFileBuffers(handle.get())) {
        return last_error("FlushFileBuffers");
    }

    if (auto result{close_file(std::move(handle))}; !result) {
        return result;
    }

    DWORD flags{MOVEFILE_REPLACE_EXISTING};
    if (mode != Publication::Replace) {
        flags |= MOVEFILE_WRITE_THROUGH;
    }

    if (!MoveFileExA(temporary, destination, flags)) {
        return last_error("MoveFileExA");
    }

    return {};
}
}

auto publish_file(std::string_view const path,
                  std::string_view const temporary_suffix,
                  std::string_view const bytes,
                  Publication const mode) noexcept -> std::expected<void, FileError> {
    FrameArray<char> temporary;
    auto const sibling{paths::concat(path, temporary_suffix, temporary)};
    auto handle{open_handle(sibling.data(), GENERIC_WRITE, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL)};
    if (!handle) {
        return std::unexpected{handle.error()};
    }

    FrameArray<char> destination;
    auto const name{paths::concat(path, {}, destination)};
    auto const result{
        finish_publication(std::move(*handle), sibling.data(), name.data(), bytes, mode)};
    if (!result) {
        if (auto cleanup{delete_file(sibling.data())}; !cleanup) {
            return cleanup;
        }
    }

    return result;
}

auto write_text_file_atomically(std::string_view const path, std::string_view const text) noexcept
    -> std::expected<void, FileError> {
    auto const parent{paths::parent(path)};
    if (!parent.empty()) {
        if (auto result{create_directories(parent)}; !result) {
            return result;
        }
    }

    static std::atomic<std::uint64_t> sequence{};
    auto const number{sequence.fetch_add(1, std::memory_order_relaxed)};
    std::array<char, 40> suffix{};
    auto* const end{suffix.data() + suffix.size()};
    suffix[0] = '.';
    auto* const separator{std::to_chars(suffix.data() + 1, end, GetCurrentProcessId()).ptr};
    *separator = '.';
    auto* const extension{std::to_chars(separator + 1, end, number).ptr};
    auto* const last{std::copy_n(".tmp", 4, extension)};
    return publish_file(path, std::string_view{suffix.data(), last}, text, Publication::Replace);
}
}
