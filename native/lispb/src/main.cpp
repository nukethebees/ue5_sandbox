#include "source_formatter.h"

#include "lispb/compile_mode.h"
#include <codegen/sexpr/source_error.h>
#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/output.h>
#include <lispb/project.h>
#include <lispb/project_loader.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;

enum class Action : std::uint8_t { generate, check, validate, expand, dump_ir };

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct Arguments {
    Action action;
    std::string target;
    fs::path project{"lispb/project.lispb"};
    fs::path build_root{fs::current_path()};
    std::optional<fs::path> depfile;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

void print_usage(std::FILE* stream) {
    std::print(stream, "usage: lispb fmt [cpp|all] [--check] <path>\n");
    std::print(stream,
               "usage: lispb <generate|check|validate|expand|dump-ir> --target <name>\n"
               "             [--project <file>] [--build-root <directory>] [--depfile <file>]\n");
}

auto parse_action(std::string_view const value) -> Action {
    if (value == "generate") {
        return Action::generate;
    }
    if (value == "check") {
        return Action::check;
    }
    if (value == "validate") {
        return Action::validate;
    }
    if (value == "expand") {
        return Action::expand;
    }
    if (value == "dump-ir") {
        return Action::dump_ir;
    }
    throw std::invalid_argument{std::format("Unknown action: {}", value)};
}

auto parse_arguments(int const argc, char const* const* const argv) -> Arguments {
    if (argc < 2) {
        throw std::invalid_argument{"Missing action"};
    }

    Arguments result{.action = parse_action(argv[1])};
    std::vector<std::string_view> seen;
    for (int index{2}; index < argc; ++index) {
        std::string_view const argument{argv[index]};
        if (std::ranges::contains(seen, argument)) {
            throw std::invalid_argument{std::format("Duplicate argument: {}", argument)};
        }
        seen.push_back(argument);

        ++index;
        if (index >= argc || std::string_view{argv[index]}.starts_with("--")) {
            throw std::invalid_argument{std::format("Missing value after {}", argument)};
        }

        if (argument == "--target") {
            result.target = argv[index];
        } else if (argument == "--project") {
            result.project = argv[index];
        } else if (argument == "--build-root") {
            result.build_root = argv[index];
        } else if (argument == "--depfile") {
            result.depfile = fs::path{argv[index]};
        } else {
            throw std::invalid_argument{std::format("Unknown argument: {}", argument)};
        }
    }
    if (result.target.empty()) {
        throw std::invalid_argument{"Missing --target"};
    }
    return result;
}

} // namespace

auto main(int const argc, char const* const* const argv) -> int {
    lispb::Compiler compiler;
    try {
        if (argc == 2 && std::string_view{argv[1]} == "--help") {
            print_usage(stdout);
            return 0;
        }
        if (argc >= 2 && std::string_view{argv[1]} == "fmt") {
            return lispb::format_command(argc, argv);
        }
        auto const arguments{parse_arguments(argc, argv)};
        auto const project{lispb::load_project(compiler.storage().syntax, arguments.project)};
        auto const targets{project.expand(arguments.target)};
        if ((arguments.action == Action::expand || arguments.action == Action::dump_ir) &&
            targets.size() != 1) {
            throw std::invalid_argument{"expand and dump-ir require a single target"};
        }
        if (arguments.depfile && targets.size() != 1) {
            throw std::invalid_argument{"--depfile requires a single target"};
        }
        if (arguments.depfile && arguments.action != Action::generate) {
            throw std::invalid_argument{"--depfile is only supported with generate"};
        }

        if (arguments.action == Action::expand) {
            std::print("{}", compiler.expand(project, targets.front()));
            return 0;
        }

        auto const build_root{fs::absolute(arguments.build_root).lexically_normal()};
        if (arguments.action == Action::dump_ir) {
            std::print("{}", compiler.dump_material(project, targets.front(), build_root));
            return 0;
        }

        for (auto const target : targets) {
            auto& compiled{compiler.compile(project,
                                            target,
                                            build_root,
                                            arguments.action == Action::validate
                                                ? lispb::CompileMode::validate
                                                : lispb::CompileMode::generate)};
            compiled.compilation.dependencies.push_back(
                fs::absolute(arguments.project).lexically_normal());

            if (arguments.action == Action::validate) {
                continue;
            }

            compiled.publication.check_only = arguments.action == Action::check;
            auto const result{lispb::publish(compiled.compilation, compiled.publication)};
            if (result != 0) {
                return result;
            }
            if (arguments.depfile) {
                lispb::write_depfile(
                    *arguments.depfile, compiled.compilation, compiled.publication);
            }
        }
        return 0;
    } catch (lispb::codegen::sexpr::SourceError const&) {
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
        print_usage(stderr);
        return 2;
    }
}
