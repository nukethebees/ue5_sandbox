#include <lispb/output.h>

#include "read_contents.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/path_utils.h>
#include <lispb/publication_options.h>
#include <lispb/text_artifact.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#endif

namespace lispb {
namespace {

auto safe_relative_output_path(Diagnostics& diagnostics,
                               std::filesystem::path const& path,
                               std::filesystem::path const& project_root)
    -> ErrorOr<std::filesystem::path> {
    using Result = ErrorOr<std::filesystem::path>;

    auto relative{path.is_absolute() ? path.lexically_relative(project_root) : path};
    relative = relative.lexically_normal();
    if (relative.empty() || relative == "." || relative.is_absolute() || relative.has_root_path()) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::generated_output_path_is_outside_the_output_root>(
                {}, path.string()));
    }

    for (auto const& component : relative) {
        if (component == "..") {
            return err<Result>(
                diagnostics.add<DiagnosticKind::generated_output_path_is_outside_the_output_root>(
                    {}, path.string()));
        }
    }

    return ok<Result>(relative);
}

auto path_is_within(std::filesystem::path const& path, std::filesystem::path const& root) -> bool {
    auto const relative{path.lexically_relative(root)};
    if (relative.empty() || relative.is_absolute() || relative.has_root_path()) {
        return false;
    }

    return std::ranges::none_of(relative, [](auto const& component) { return component == ".."; });
}

auto validate_destination(Diagnostics& diagnostics,
                          std::filesystem::path const& destination,
                          std::filesystem::path const& output_root) -> DiagnosticId {
    std::error_code error;
    auto const canonical_root{std::filesystem::weakly_canonical(output_root, error)};
    if (error) {
        return diagnostics.add<DiagnosticKind::cannot_resolve_generated_output_root>(
            {}, output_root.string(), error.message());
    }

    auto const canonical_parent{
        std::filesystem::weakly_canonical(destination.parent_path(), error)};
    if (error) {
        return diagnostics.add<DiagnosticKind::cannot_resolve_generated_output_directory>(
            {}, destination.parent_path().string(), error.message());
    }

    if (!path_is_within(canonical_parent, canonical_root) && canonical_parent != canonical_root) {
        return diagnostics.add<DiagnosticKind::generated_output_path_escapes_the_output_root>(
            {}, destination.string());
    }

    auto const destination_exists{std::filesystem::exists(destination, error)};
    if (error) {
        return diagnostics.add<DiagnosticKind::cannot_inspect_generated_output_path>(
            {}, destination.string(), error.message());
    }

    if (destination_exists && std::filesystem::is_symlink(destination, error)) {
        return diagnostics.add<DiagnosticKind::generated_output_file_must_not_be_a_symbolic_link>(
            {}, destination.string());
    }

    if (error) {
        return diagnostics.add<DiagnosticKind::cannot_inspect_generated_output_path>(
            {}, destination.string(), error.message());
    }

    return {};
}

auto path_exists(Diagnostics& diagnostics, std::filesystem::path const& path) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    std::error_code ec;
    auto exists{std::filesystem::exists(path, ec)};
    if (ec) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::cannot_inspect_path>({}, path.string(), ec.message()));
    }

    return ok<Result>(exists);
}

auto create_output_directory(Diagnostics& diagnostics, std::filesystem::path const& path)
    -> DiagnosticId {
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    if (ec) {
        return diagnostics.add<DiagnosticKind::cannot_create_directory>(
            {}, path.string(), ec.message());
    }

    return {};
}

auto read_file(Diagnostics& diagnostics, std::filesystem::path const& path)
    -> ErrorOr<std::optional<std::string>> {
    using Result = ErrorOr<std::optional<std::string>>;

    std::ifstream input{path, std::ios::binary};
    if (!input) {
        auto const read_error{errno};
        auto path_exists_result{path_exists(diagnostics, path)};
        RETURN_IF_ERROR(path_exists_result);
        if (!(*path_exists_result)) {
            return ok<Result>(std::nullopt);
        }

        return err<Result>(diagnostics.add<DiagnosticKind::cannot_read_file>(
            {}, path.string(), std::generic_category().message(read_error)));
    }

    return read_contents(diagnostics, input, path);
}

auto replace_file(Diagnostics& diagnostics,
                  std::filesystem::path const& source,
                  std::filesystem::path const& destination) -> DiagnosticId {
#if defined(_WIN32)
    if (!MoveFileExW(source.c_str(),
                     destination.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        auto const ec{std::error_code{static_cast<int>(GetLastError()), std::system_category()}};
        return diagnostics.add<DiagnosticKind::cannot_replace_generated_file>(
            {}, destination.string(), ec.message());
    }
#else
    std::error_code ec;
    std::filesystem::rename(source, destination, ec);
    if (ec) {
        return diagnostics.add<DiagnosticKind::cannot_replace_generated_file>(
            {}, destination.string(), ec.message());
    }
#endif
    return {};
}

auto write_file_atomically(Diagnostics& diagnostics,
                           std::filesystem::path const& destination,
                           std::string_view const content,
                           std::filesystem::path const& output_root) -> DiagnosticId {
    using Result = DiagnosticId;

    RETURN_IF_ERROR(create_output_directory(diagnostics, destination.parent_path()));

    RETURN_IF_ERROR(validate_destination(diagnostics, destination, output_root));

    auto temporary{destination};
    temporary += ".lispb.tmp";
    std::error_code error;
    std::filesystem::remove(temporary, error);
    if (error) {
        return diagnostics.add<DiagnosticKind::cannot_remove_file>(
            {}, temporary.string(), error.message());
    }

    struct TemporaryOutput {
        std::filesystem::path path;
        ~TemporaryOutput() {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
    } cleanup{temporary};
    std::ofstream output{temporary, std::ios::binary | std::ios::trunc};
    if (!output) {
        return diagnostics.add<DiagnosticKind::cannot_write_generated_file>(
            {}, temporary.string(), std::generic_category().message(errno));
    }

    output.write(content.data(), static_cast<std::streamsize>(content.size()));
    output.close();
    if (!output) {
        return diagnostics.add<DiagnosticKind::failed_while_writing_generated_file>(
            {}, temporary.string(), std::generic_category().message(errno));
    }

    return replace_file(diagnostics, temporary, destination);
}

} // namespace

auto compare_artifacts(Diagnostics& diagnostics,
                       std::span<TextArtifact const> artifacts,
                       PublicationOptions const& options)
    -> ErrorOr<std::vector<OutdatedArtifact>> {
    using Result = ErrorOr<std::vector<OutdatedArtifact>>;

    std::vector<OutdatedArtifact> outdated;
    std::set<std::string> selected;

    auto const count{artifacts.size()};
    for (std::size_t index{}; index < count; ++index) {
        auto const& artifact{artifacts[index]};
        auto relative{safe_relative_output_path(diagnostics, artifact.path, options.path_base)};
        RETURN_IF_ERROR(relative);

        if (!selected.insert(output_path_key(*relative)).second) {
            return err<Result>(diagnostics.add<DiagnosticKind::duplicate_generated_output_path>(
                {}, relative->generic_string()));
        }

        auto const destination{options.output_root / *relative};
        RETURN_IF_ERROR(validate_destination(diagnostics, destination, options.output_root));

        auto current{read_file(diagnostics, destination)};
        RETURN_IF_ERROR(current);
        if (*current != artifact.content) {
            outdated.push_back({index, std::move(*relative)});
        }
    }

    return ok<Result>(std::move(outdated));
}

auto publish(Diagnostics& diagnostics,
             std::span<TextArtifact const> artifacts,
             PublicationOptions const& options) -> DiagnosticId {
    using Result = DiagnosticId;

    auto outdated{compare_artifacts(diagnostics, artifacts, options)};
    RETURN_IF_ERROR(outdated);

    auto const& root{options.output_root};
    for (auto const& output : *outdated) {
        RETURN_IF_ERROR(write_file_atomically(
            diagnostics, root / output.relative, artifacts[output.index].content, root));
    }

    return {};
}

} // namespace lispb
