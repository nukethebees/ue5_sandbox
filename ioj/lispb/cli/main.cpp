
#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/output.h>
#include <lispb/project.h>
#include <lispb/project_loader.h>
#include <lispb/source_formatter.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <print>
#include <string_view>

namespace {
using namespace lispb;

auto execute(Compiler& compiler, int argc, char const* const* argv, bool format) -> ErrorOr<int> {
    using Result = ErrorOr<int>;

    auto& diagnostics{compiler.diagnostics()};

    if (format) {
        if (argc != 4 || std::string_view{argv[2]} != "all") {
            return err<Result>(diagnostics.add<DiagnosticKind::expected_fmt_all_file>({}));
        }

        RETURN_IF_ERROR(format_source_file(diagnostics, compiler.sources(), argv[3]));
        return ok<Result>(0);
    }

    if (argc != 4) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::expected_a_manifest_action_and_module_name>({}));
    }

    auto const action{std::string_view{argv[2]}};
    if (action != "--compile" && action != "--check") {
        return err<Result>(diagnostics.add<DiagnosticKind::unknown_action>({}, action));
    }

    auto const project{
        lispb::load_project(diagnostics, compiler.sources(), compiler.expansions(), argv[1])};
    RETURN_IF_ERROR(project);

    auto const selected{project->find_module(argv[3])};
    if (!selected) {
        return err<Result>(diagnostics.add<DiagnosticKind::unknown_lispb_module>({}, argv[3]));
    }

    auto compiled{compiler.compile(*project, *selected)};
    RETURN_IF_ERROR(compiled);

    if (action == "--check") {
        auto comparison{
            compare_artifacts(diagnostics, compiled->compilation, compiled->publication)};
        RETURN_IF_ERROR(comparison);

        for (auto const& path : comparison->outdated_paths) {
            std::println("Stale {}", path.generic_string());
        }

        return ok<Result>(comparison->status == ArtifactStatus::current ? 0 : 1);
    }

    RETURN_IF_ERROR(publish(diagnostics, compiled->compilation, compiled->publication));
    return ok<Result>(0);
}
}

auto main(int argc, char const* const* argv) -> int {
    lispb::Compiler compiler;
    auto const format{argc >= 2 && std::string_view{argv[1]} == "fmt"};

    auto status{execute(compiler, argc, argv, format)};
    if (status) {
        return *status;
    }

    auto const& diagnostics{compiler.diagnostics()};

    for (auto const& message : diagnostics.render(compiler.sources(), compiler.expansions())) {
        std::println(stderr, "{}: {}", format ? "lispb fmt" : "lispb", message);
    }

    if (!format && !diagnostics.span(status.error()).file.value) {
        std::println(
            stderr,
            "usage: lispb <project.lispb> --<compile|check> <module>\n       lispb fmt all <file>");
    }

    return 2;
}
