
#include <lispb/compilation.h>
#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/output.h>
#include <lispb/publication_options.h>
#include <lispb/source_formatter.h>
#include <lispb/syntax_indices.h>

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
                 "usage: lispb --<compile|check> <output-root> "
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

    if (argc < 5 || !*argv[2]) {
        return ok<Result>(usage());
    }

    std::error_code error;
    auto const base{std::filesystem::current_path(error)};
    if (error) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::cannot_resolve_path>({}, ".", error.message()));
    }

    PublicationOptions const publication{.path_base = base,
                                         .output_root = (base / argv[2]).lexically_normal()};

    int i{3};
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
        auto outdated{compare_artifacts(diagnostics, compiled->artifacts, publication)};
        RETURN_IF_ERROR(outdated);

        for (auto const& artifact : *outdated) {
            std::println("Stale {}", artifact.relative.generic_string());
        }

        return ok<Result>(outdated->empty() ? 0 : 1);
    }

    RETURN_IF_ERROR(publish(diagnostics, compiled->artifacts, publication));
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

    if (!format && diagnostics.span(status.error()).file == lispb::SourceFileId{}) {
        return usage();
    }

    return 2;
}
