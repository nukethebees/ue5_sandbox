#include <bee/output.h>

#include <ioj/ascii.h>
#include <ioj/files.h>
#include <ioj/linear_set.h>
#include <ioj/paths.h>

#include <bee/diagnostics.h>
#include <bee/path_utils.h>
#include <bee/publication_options.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <utility>

namespace bee {
namespace {
using ioj::FrameArray;

auto message(ioj::FileError error) -> std::string {
    return std::format("{} failed (Windows error {})", error.operation, error.code);
}

auto relative_output(Diagnostics& diagnostics,
                     std::string_view path,
                     std::string_view project) noexcept -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;
    auto const outside = [&] {
        return err<Result>(
            diagnostics.add<DiagnosticKind::GeneratedOutputPathIsOutsideTheOutputRoot>({}, path));
    };
    auto const drive{path.size() >= 3 && path[1] == ':' && (path[2] == '/' || path[2] == '\\')};
    auto const network{path.starts_with("\\\\") || path.starts_with("//")};
    if (path.empty() || path.contains('\0') || path.substr(drive ? 2 : 0).contains(':') ||
        (!network && (path.starts_with('/') || path.starts_with('\\')))) {
        return outside();
    }

    FrameArray<char> joined;
    FrameArray<char> buffer;
    auto const full{ioj::absolute_path(
        drive || network ? path : ioj::paths::join(project, path, joined), buffer)};
    if (!full) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::CannotResolvePath>({}, path, message(full.error())));
    }

    if (full->size() <= project.size() ||
        !ioj::equals_ignore_case(full->substr(0, project.size()), project) ||
        (!project.ends_with('\\') && (*full)[project.size()] != '\\') ||
        ioj::paths::filename(*full).empty()) {
        return outside();
    }

    std::string relative{full->substr(project.size() + (project.ends_with('\\') ? 0 : 1))};
    std::ranges::replace(relative, '\\', '/');
    return relative;
}
}

auto compare_files(Diagnostics& diagnostics,
                   OutputFiles const& files,
                   PublicationOptions const& options) noexcept -> ErrorOr<OutputComparison> {
    using Result = ErrorOr<OutputComparison>;
    FrameArray<char> project_buffer;
    auto const project{ioj::absolute_path(options.path_base, project_buffer)};
    if (!project) {
        return err<Result>(diagnostics.add<DiagnosticKind::CannotResolvePath>(
            {}, options.path_base, message(project.error())));
    }

    // Trim the project directory before comparing output paths.
    auto const directory{project->ends_with('\\') || project->ends_with('/')
                             ? ioj::paths::parent(*project)
                             : *project};

    OutputComparison result;
    auto const count{files.paths.size()};
    ioj::LinearSet<std::string> selected;
    selected.reserve(count);
    FrameArray<char> joined;
    FrameArray<char> bytes;
    for (std::uint32_t index{}; index < count; ++index) {
        auto relative{
            relative_output(diagnostics, files.files.path(files.paths[index]), directory)};
        RETURN_IF_ERROR(relative);
        auto const destination{ioj::paths::join(options.output_root, *relative, joined)};
        auto key{output_path_key(diagnostics, destination)};
        RETURN_IF_ERROR(key);
        if (!selected.insert(std::move(*key))) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::DuplicateGeneratedOutputPath>({}, *relative));
        }

        auto const id{result.files.register_path(destination)};
        auto const current{result.files.read(id, bytes)};
        if (!current && !ioj::is_missing(current.error())) {
            return err<Result>(diagnostics.add<DiagnosticKind::CannotReadFile>(
                {}, destination, message(current.error())));
        }
        if (!current || *current != files.storage.view(files.contents[index])) {
            result.outdated.push_back({index, result.files.register_path(*relative), id});
        }
    }
    return result;
}

auto publish(Diagnostics& diagnostics,
             OutputFiles const& files,
             PublicationOptions const& options) noexcept -> DiagnosticId {
    using Result = DiagnosticId;
    auto comparison{compare_files(diagnostics, files, options)};
    RETURN_IF_ERROR(comparison);

    for (auto const& row : comparison->outdated) {
        auto const path{comparison->files.path(row.destination)};
        auto const parent{ioj::paths::parent(path)};
        auto const directory{comparison->files.register_path(parent)};
        if (auto created{comparison->files.create_directories(directory)}; !created) {
            return diagnostics.add<DiagnosticKind::CannotCreateDirectory>(
                {}, parent, message(created.error()));
        }

        auto const written{comparison->files.write(row.destination,
                                                   files.storage.view(files.contents[row.index]))};
        if (!written) {
            return diagnostics.add<DiagnosticKind::CannotWriteGeneratedFile>(
                {}, path, message(written.error()));
        }
    }
    return {};
}
}
