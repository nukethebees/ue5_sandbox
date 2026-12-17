#include <ioj/expected.h>

#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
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
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::expected_fmt_all_file>({}));
        }
        if (auto error{format_source_file(diagnostics, compiler.sources(), argv[3])}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }
        return ioj::ok<Result>(0);
    }
    if (argc != 4) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::expected_a_manifest_action_and_module_name>({}));
    }
    auto const action{std::string_view{argv[2]}};
    if (action != "--compile" && action != "--check") {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::unknown_action>({}, action));
    }

    auto const project{lispb::load_project(diagnostics, compiler.sources(), argv[1])};
    if (!project) {
        return ioj::err<Result>(project.error());
    }
    auto const selected{project->find_module(argv[3])};
    if (!selected) {
        return ioj::err<Result>(diagnostics.add<DiagnosticKind::unknown_lispb_module>({}, argv[3]));
    }

    auto compiled{compiler.compile(*project, *selected)};
    if (!compiled) {
        return ioj::err<Result>(compiled.error());
    }
    if (action == "--check") {
        auto comparison{
            compare_artifacts(diagnostics, compiled->compilation, compiled->publication)};
        if (!comparison) {
            return ioj::err<Result>(comparison.error());
        }
        for (auto const& path : comparison->outdated_paths) {
            std::println("Stale {}", path.generic_string());
        }
        return ioj::ok<Result>(comparison->status == ArtifactStatus::current ? 0 : 1);
    }
    if (auto error{publish(diagnostics, compiled->compilation, compiled->publication)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }
    return ioj::ok<Result>(0);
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
    for (auto const& message : diagnostics.render(compiler.sources())) {
        std::println(stderr, "{}: {}", format ? "lispb fmt" : "lispb", message);
    }
    if (!format && !diagnostics.span(status.error()).file.value) {
        std::println(
            stderr,
            "usage: lispb <project.lispb> --<compile|check> <module>\n       lispb fmt all <file>");
    }
    return 2;
}
