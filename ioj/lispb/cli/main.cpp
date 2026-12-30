#include <ioj/files.h>
#include <ioj/frame_array.h>

#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/output.h>
#include <lispb/publication_options.h>
#include <lispb/source_formatter.h>
#include <lispb/syntax_indices.h>

#include <cstdint>
#include <cstdio>
#include <format>
#include <print>
#include <string_view>

namespace {
using namespace lispb;

auto usage() -> int {
    std::println(stderr,
                 "usage: lispb --<compile|check> <output-root> "
                 "-- <source>...\n       lispb fmt all <file>");
    return 2;
}

auto execute(Compiler& compiler, int argc, char const* const* argv, bool format) -> ErrorOr<int> {
    using Result = ErrorOr<int>;

    auto& diagnostics{compiler.diagnostics()};

    if (format) {
        if (argc != 4 || std::string_view{argv[2]} != "all") {
            return err<Result>(diagnostics.add<DiagnosticKind::ExpectedFmtAllFile>({}));
        }

        RETURN_IF_ERROR(
            format_source_file(diagnostics, compiler.strings(), compiler.sources(), argv[3]));
        return ok<Result>(0);
    }

    if (argc < 2) {
        return ok<Result>(usage());
    }

    auto const action{std::string_view{argv[1]}};
    if (action != "--compile" && action != "--check") {
        return err<Result>(diagnostics.add<DiagnosticKind::UnknownAction>({}, action));
    }

    if (argc < 5 || !*argv[2] || std::string_view{argv[3]} != "--") {
        return ok<Result>(usage());
    }

    ioj::FrameArray<char> base_buffer;
    auto const base{ioj::absolute_path(".", base_buffer)};
    if (!base) {
        return err<Result>(diagnostics.add<DiagnosticKind::CannotResolvePath>(
            {}, ".", std::format("Windows error {}", base.error().code)));
    }

    ioj::FrameArray<char> output_buffer;
    auto const output{ioj::absolute_path(argv[2], output_buffer)};
    if (!output) {
        return err<Result>(diagnostics.add<DiagnosticKind::CannotResolvePath>(
            {}, argv[2], std::format("Windows error {}", output.error().code)));
    }

    PublicationOptions const publication{.path_base = *base, .output_root = *output};
    ioj::FrameArray<std::string_view> sources;
    sources.reserve(static_cast<std::uint32_t>(argc - 4));
    for (int index{4}; index < argc; ++index) {
        sources.push_back(argv[index]);
    }
    auto compiled{compiler.compile(sources.view(), *base)};
    RETURN_IF_ERROR(compiled);

    if (action == "--check") {
        auto comparison{compare_files(diagnostics, *compiled, publication)};
        RETURN_IF_ERROR(comparison);

        for (auto const& file : comparison->outdated) {
            std::println("Stale {}", comparison->files.path(file.relative));
        }

        return ok<Result>(comparison->outdated.empty() ? 0 : 1);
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

    if (!format && diagnostics.span(status.error()).file == lispb::SourceFileId{}) {
        return usage();
    }

    return 2;
}
