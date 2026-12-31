#include "format_generated.h"

#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/index_span.h>
#include <ioj/paths.h>
#include <ioj/string_storage.h>
#include <ioj/virtual_array.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/output_files.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

namespace lispb::cpp::detail {
namespace {

auto describe_file_error(ioj::FileError error) -> std::string {
    return std::format("{} failed (Windows error {})", error.operation, error.code);
}

struct FormatTemporaries {
    ~FormatTemporaries() {
        for (auto const directory : directories.view()) {
            (void)files.remove_tree(directory);
        }
    }

    ioj::FileManager files;
    ioj::FrameArray<ioj::FileId> directories;
    ioj::FrameArray<ioj::FileId> paths;
};

auto create_temporary(Diagnostics& diagnostics,
                      FormatTemporaries& batch,
                      std::string_view root,
                      std::string_view filename) noexcept -> ErrorOr<ioj::FileId> {
    using Result = ErrorOr<ioj::FileId>;
    static std::atomic<unsigned> sequence{};
    auto const stamp{std::chrono::steady_clock::now().time_since_epoch().count()};
    ioj::FrameArray<char> buffer;
    for (;;) {
        auto const directory{
            ioj::paths::join(root, std::format("lispb-format-{}-{}", stamp, sequence++), buffer)};
        auto const id{batch.files.register_path(directory)};
        auto const created{batch.files.create_directory(id)};
        if (!created) {
            if (created.error().code == ERROR_ALREADY_EXISTS) {
                continue;
            }
            return err<Result>(diagnostics.add<DiagnosticKind::CannotCreateDirectory>(
                {}, directory, describe_file_error(created.error())));
        }

        batch.directories.push_back(id);
        auto const file{
            batch.files.register_path(ioj::paths::join(batch.files.path(id), filename, buffer))};
        batch.paths.push_back(file);
        return file;
    }
}

auto style_path(Diagnostics& diagnostics,
                ioj::FileManager& files,
                std::string_view destination) noexcept -> ErrorOr<ioj::FileId> {
    using Result = ErrorOr<ioj::FileId>;
    ioj::FrameArray<char> absolute;
    auto const resolved{ioj::absolute_path(destination, absolute)};
    if (!resolved) {
        return err<Result>(diagnostics.add<DiagnosticKind::CannotResolvePath>(
            {}, destination, describe_file_error(resolved.error())));
    }

    auto directory{ioj::paths::parent(*resolved)};
    ioj::FrameArray<char> buffer;
    while (!directory.empty()) {
        auto const candidate{ioj::paths::join(directory, ".clang-format", buffer)};
        auto const id{files.register_path(candidate)};
        auto const attributes{files.attributes(id)};
        if (attributes && !attributes->directory()) {
            return id;
        }

        if (!attributes && !ioj::is_missing(attributes.error())) {
            return err<Result>(diagnostics.add<DiagnosticKind::CannotInspectPath>(
                {}, candidate, describe_file_error(attributes.error())));
        }

        auto const parent{ioj::paths::parent(directory)};
        if (parent == directory) {
            break;
        }

        directory = parent;
    }

    return err<Result>(
        diagnostics.add<DiagnosticKind::NoClangFormatFoundForGeneratedFile>({}, destination));
}

auto append_normalized(ioj::StringStorage& result, std::string_view content) -> ioj::IndexSpan {
    auto const first{result.size()};
    auto const length{content.size()};

    for (std::size_t index{}; index < length; ++index) {
        if (content[index] == '\r') {
            if (index + 1 < length && content[index + 1] == '\n') {
                ++index;
            }

            result.push_back('\n');
        } else {
            result.push_back(content[index]);
        }
    }

    return ioj::IndexSpan::from_half_open(first, result.size());
}

auto quote_argument(std::string_view argument) -> std::string {
    std::string result{"\""};
    std::size_t backslashes{};

    for (char const character : argument) {
        if (character == '\\') {
            ++backslashes;
            continue;
        }

        result.append(character == '"' ? backslashes * 2 + 1 : backslashes, '\\');
        result += character;
        backslashes = 0;
    }

    result.append(backslashes * 2, '\\');
    result += '"';

    return result;
}

auto run_formatter(Diagnostics& diagnostics,
                   ioj::FileManager const& files,
                   ioj::FileId file_list,
                   ioj::FileId style) -> DiagnosticId {
    constexpr char executable[]{IOJ_CLANG_FORMAT_EXECUTABLE};
    auto command{std::format("{} -i {} {}",
                             quote_argument(executable),
                             quote_argument(std::format("--style=file:{}", files.path(style))),
                             quote_argument(std::format("--files={}", files.path(file_list))))};

    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};

    if (!CreateProcessA(executable,
                        command.data(),
                        nullptr,
                        nullptr,
                        false,
                        CREATE_NO_WINDOW,
                        nullptr,
                        nullptr,
                        &startup,
                        &process)) {
        auto const error{GetLastError()};
        return diagnostics.add<DiagnosticKind::CannotLaunchClangFormat>(
            {}, executable, std::format("Windows error {}", error));
    }

    ioj::FileHandle const child{process.hProcess};
    CloseHandle(process.hThread);
    if (WaitForSingleObject(child.get(), INFINITE) != WAIT_OBJECT_0) {
        auto const error{GetLastError()};
        return diagnostics.add<DiagnosticKind::CannotLaunchClangFormat>(
            {}, executable, std::format("WaitForSingleObject failed (Windows error {})", error));
    }

    DWORD exit_code{};
    if (!GetExitCodeProcess(child.get(), &exit_code)) {
        auto const error{GetLastError()};
        return diagnostics.add<DiagnosticKind::CannotLaunchClangFormat>(
            {}, executable, std::format("GetExitCodeProcess failed (Windows error {})", error));
    }
    if (exit_code != 0) {
        return diagnostics.add<DiagnosticKind::ClangFormatFailedForGeneratedOutput>({});
    }
    return {};
}

}

auto format_generated(Diagnostics& diagnostics, OutputFiles& files, std::string_view project_root)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto const file_count{files.paths.size()};
    if (file_count == 0) {
        return {};
    }

    ioj::FrameArray<char> root_buffer;
    auto const root{ioj::temporary_directory(root_buffer)};
    if (!root) {
        return diagnostics.add<DiagnosticKind::CannotResolvePath>(
            {}, "temporary directory", describe_file_error(root.error()));
    }

    FormatTemporaries batch;
    batch.paths.reserve(file_count * 2);
    batch.directories.reserve(file_count * 2);
    ioj::FrameArray<ioj::FileId> styles;
    styles.reserve(file_count);
    ioj::FrameArray<char> joined;
    for (std::uint32_t index{}; index < file_count; ++index) {
        auto const path{files.files.path(files.paths[index])};
        auto const rooted{path.starts_with('/') || path.starts_with('\\') ||
                          (path.size() >= 2 && path[1] == ':')};
        auto const destination{rooted ? path : ioj::paths::join(project_root, path, joined)};
        auto const style{style_path(diagnostics, batch.files, destination)};
        RETURN_IF_ERROR(style);
        styles.push_back(*style);

        // Preserve the basename so clang-format recognizes the source's matching header.
        auto const input{
            create_temporary(diagnostics, batch, *root, ioj::paths::filename(destination))};
        RETURN_IF_ERROR(input);
        if (auto written{batch.files.write(*input, files.storage.view(files.contents[index]))};
            !written) {
            return diagnostics.add<DiagnosticKind::CannotWriteTemporaryClangFormatInput>(
                {}, batch.files.path(*input), describe_file_error(written.error()));
        }
    }

    ioj::FrameArray<ioj::FileId> group_storage;
    group_storage.reserve(file_count);
    for (auto const style : styles.view()) {
        group_storage.push_back(style);
    }
    auto groups{group_storage.view()};
    std::ranges::sort(groups, {}, [&](ioj::FileId id) { return batch.files.path(id); });
    groups = groups.first(groups.size() - std::ranges::unique(groups).size());
    for (auto const style : groups) {
        auto const list{create_temporary(diagnostics, batch, *root, "files.txt")};
        RETURN_IF_ERROR(list);

        std::string contents;
        for (std::uint32_t index{}; index < file_count; ++index) {
            if (styles[index] == style) {
                contents += batch.files.path(batch.paths[index]);
                contents += '\n';
            }
        }
        std::ranges::replace(contents, '\\', '/');

        if (auto written{batch.files.write(*list, contents)}; !written) {
            return diagnostics.add<DiagnosticKind::CannotWriteTemporaryClangFormatFileList>(
                {}, batch.files.path(*list), describe_file_error(written.error()));
        }

        RETURN_IF_ERROR(run_formatter(diagnostics, batch.files, *list, style));
    }

    ioj::StringStorage storage;
    ioj::VirtualArray<ioj::IndexSpan> formatted;
    formatted.reserve(file_count);
    ioj::FrameArray<char> buffer;
    for (std::uint32_t index{}; index < file_count; ++index) {
        auto const input{batch.paths[index]};
        auto const content{batch.files.read(input, buffer)};
        if (!content) {
            return diagnostics.add<DiagnosticKind::CannotReadFormattedGeneratedOutput>(
                {}, batch.files.path(input), describe_file_error(content.error()));
        }
        formatted.push_back(append_normalized(storage, *content));
    }

    files.storage = std::move(storage);
    files.contents = std::move(formatted);
    return {};
}

}
