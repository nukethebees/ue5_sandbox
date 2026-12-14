#include "source_formatter.h"

#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/output.h>
#include <lispb/project.h>
#include <lispb/project_loader.h>
#include <lispb/syntax/source_error.h>

#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <print>
#include <stdexcept>
#include <string_view>

auto main(int const argc, char const* const* const argv) -> int {
    lispb::Compiler compiler;
    try {
        if (argc >= 2 && std::string_view{argv[1]} == "fmt") {
            return lispb::format_command(argc, argv);
        }
        if (argc != 4) {
            throw std::invalid_argument{"Expected a manifest, action and module name"};
        }
        auto const action{std::string_view{argv[2]}};
        if (action != "--compile" && action != "--check") {
            throw std::invalid_argument{std::format("Unknown action: {}", action)};
        }
        auto const project{lispb::load_project(compiler.storage().syntax, argv[1])};
        auto const selected{project.find_module(argv[3])};
        if (!selected) {
            throw std::invalid_argument{std::format("Unknown Lispb module: {}", argv[3])};
        }
        auto& compiled{compiler.compile(project, *selected)};
        if (action == "--check") {
            return lispb::compare_artifacts(compiled.compilation, compiled.publication);
        }
        return lispb::publish(compiled.compilation, compiled.publication);
    } catch (lispb::SourceError const&) {
        auto const& diagnostics{compiler.storage().diagnostics};
        auto const count{diagnostics.size()};
        for (std::uint32_t index{}; index < count; ++index) {
            std::println(
                stderr,
                "lispb: {}",
                diagnostics.format(lispb::DiagnosticId{index}, compiler.storage().sources));
        }
        return 2;
    } catch (std::exception const& error) {
        std::println(stderr, "lispb: {}", error.what());
        std::println(
            stderr,
            "usage: lispb <project.lispb> --<compile|check> <module>\n       lispb fmt all <file>");
        return 2;
    }
}
