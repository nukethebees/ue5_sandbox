
#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/output.h>
#include <lispb/publication_options.h>
#include <lispb/source_formatter.h>

#include <cstdio>
#include <filesystem>
#include <print>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
using namespace lispb;

auto usage() -> int {
    std::println(stderr,
                 "usage: lispb --<compile|check> <owner> <output-root> [--other-root <path>]... "
                 "[--reference <path> <tag>...] -- <source>...\n       lispb fmt all <file>");
    return 2;
}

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

    if (argc < 2) {
        return ok<Result>(usage());
    }

    auto const action{std::string_view{argv[1]}};
    if (action != "--compile" && action != "--check") {
        return err<Result>(diagnostics.add<DiagnosticKind::unknown_action>({}, action));
    }

    if (argc < 6) {
        return ok<Result>(usage());
    }

    auto const owner{std::string_view{argv[2]}};
    if (owner.empty() || owner.find_first_of("\t\r\n") != owner.npos || !*argv[3]) {
        return ok<Result>(usage());
    }

    std::error_code error;
    auto const base{std::filesystem::current_path(error)};
    if (error) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::cannot_resolve_path>({}, ".", error.message()));
    }

    PublicationOptions publication{
        .path_base = base, .output_root = (base / argv[3]).lexically_normal(), .entry = argv[2]};
    int i{4};
    while (i < argc && std::string_view{argv[i]} == "--other-root") {
        if (++i == argc || !*argv[i] || std::string_view{argv[i]}.starts_with("--")) {
            return ok<Result>(usage());
        }

        publication.output_roots.push_back((base / argv[i++]).lexically_normal());
    }

    std::filesystem::path reference;
    std::vector<std::string_view> roots;
    if (i < argc && std::string_view{argv[i]} == "--reference") {
        if (++i == argc || !*argv[i] || std::string_view{argv[i]}.starts_with("--")) {
            return ok<Result>(usage());
        }

        reference = argv[i++];
        while (i < argc && !std::string_view{argv[i]}.starts_with("--")) {
            roots.emplace_back(argv[i++]);
        }
        if (roots.empty()) {
            return ok<Result>(usage());
        }
    }

    if (i + 1 >= argc || std::string_view{argv[i]} != "--") {
        return ok<Result>(usage());
    }

    std::vector<std::filesystem::path> sources{argv + i + 1, argv + argc};
    auto compiled{compiler.compile(sources, base, reference, roots)};
    RETURN_IF_ERROR(compiled);

    if (action == "--check") {
        auto comparison{compare_artifacts(diagnostics, *compiled, publication)};
        RETURN_IF_ERROR(comparison);

        for (auto const& path : comparison->outdated_paths) {
            std::println("Stale {}", path.generic_string());
        }

        return ok<Result>(comparison->status == ArtifactStatus::current ? 0 : 1);
    }

    RETURN_IF_ERROR(publish(diagnostics, *compiled, publication));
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
        return usage();
    }

    return 2;
}
