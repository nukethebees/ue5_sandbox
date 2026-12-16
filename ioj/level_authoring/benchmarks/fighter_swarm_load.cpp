#include "level_dsl.h"
#include "level_processing.h"
#include <ioj/levels/diagnostics.h>
#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/levels/level_definition.h>
#include <ioj/rotator_types.h>
#include <ioj/s7/ast_limits.h>
#include <ioj/s7/ast_result.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/interpreter_options.h>
#include <ioj/s7/sources.h>
#include <ioj/vector.h>

#include <windows.h>

#include <psapi.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <format>
#include <memory>
#include <print>
#include <string_view>
#include <utility>

namespace {
using Clock = std::chrono::steady_clock;
namespace authoring = ioj::levels::authoring;
namespace s7 = ioj::s7;

auto milliseconds(Clock::time_point start, Clock::time_point end) -> double {
    return std::chrono::duration<double, std::milli>{end - start}.count();
}

auto check_fighters(ioj::levels::LevelDefinition const& level) -> bool {
    auto const fighters{level.entities()};
    auto const count{fighters.size()};
    if (count != 100'000) {
        std::println(stderr, "Expected 100000 fighters, read {}", count);
        return false;
    }

    constexpr std::array row_centres_cm{-100'000., -300'000., 100'000., 300'000.};
    for (std::size_t i{}; i < count; ++i) {
        auto const wing{i / 5000};
        auto const slot{i % 5000};
        auto const x{-980'000. + 400'000. * (wing % 5) + 15'000. * (slot % 25)};
        auto const y{row_centres_cm[wing / 5] - 67'500. + 15'000. * (slot / 25 % 10)};
        auto const z{-142'500. + 15'000. * (slot / 250)};
        auto const team{wing < 10 ? ioj::Team::Blue : ioj::Team::Red};
        auto const& fighter{fighters[i]};
        if (fighter.archetype != ioj::levels::EntityArchetype::Fighter || fighter.team != team ||
            fighter.position != ioj::Vector3f{x, y, z} || fighter.spawn_time_seconds.get() != 0 ||
            fighter.rotation != ioj::Rotator3d{0., wing < 10 ? 90. : -90., 0.} ||
            fighter.id.value != std::format("{:s}-fighter-{}", team, i % 50'000)) {
            std::println(stderr, "Unexpected fighter at row {}", i);
            return false;
        }
    }
    return true;
}

auto run_phase(s7::Interpreter& interpreter,
               s7::S7Sources& sources,
               std::string_view procedure,
               s7::AstLimits limits = {}) -> s7::AstResult {
    auto const source{std::format("(import \"FighterSwarmBenchmark/load-phases.scm\" {0}) "
                                  "(export result) (define result ({0}))",
                                  procedure)};
    return interpreter.import_source_ast(sources, source, procedure, "result", limits);
}

auto report_error(s7::AstDiagnostics const& diagnostics) -> int {
    for (auto const& diagnostic : diagnostics) {
        std::println(stderr, "{}: {}", diagnostic.node_path, diagnostic.message);
    }
    return 1;
}
}

int main(int argc, char** argv) {
    if (argc != 3 ||
        (std::string_view{argv[2]} != "grid" && std::string_view{argv[2]} != "direct")) {
        std::println(stderr, "Usage: fighter-swarm-load <LevelScripts directory> <grid|direct>");
        return 2;
    }

    auto const start{Clock::now()};
    s7::S7Sources sources;
    s7::InterpreterOptions options;
    options.script_library_root_utf8 = argv[1];
    auto interpreter{std::make_unique<s7::Interpreter>(std::move(options))};
    auto const initialized{interpreter->evaluate(authoring::detail::level_dsl_source())};
    if (!initialized) {
        std::println(stderr, "{}", initialized.error());
        return 1;
    }

    auto const ready{interpreter->import_ast(
        sources, argv[1], "FighterSwarmBenchmark/load-phases.scm", "ready")};
    if (!ready) {
        return report_error(ready.error());
    }

    auto const setup{Clock::now()};
    auto const built{
        run_phase(*interpreter,
                  sources,
                  std::string_view{argv[2]} == "grid" ? "build-grid!" : "build-direct!")};
    if (!built) {
        return report_error(built.error());
    }

    auto const formation{Clock::now()};
    auto const constructed{run_phase(*interpreter, sources, "construct!")};
    if (!constructed) {
        return report_error(constructed.error());
    }

    auto const constructed_at{Clock::now()};
    auto const ast{run_phase(*interpreter,
                             sources,
                             "finished-level",
                             {.max_nodes = 3'000'000, .max_child_indices = 3'000'000})};
    if (!ast) {
        return report_error(ast.error());
    }

    auto const materialized{Clock::now()};
    interpreter.reset();
    auto const released{Clock::now()};

    auto input{authoring::read_level_input(*ast, ast->root)};
    if (!input) {
        return report_error(input.error());
    }

    auto const decoded{Clock::now()};
    auto const level{authoring::detail::process_level(std::move(*input))};
    auto const finished{Clock::now()};
    if (!level) {
        std::println(stderr, "{}", ioj::levels::format_diagnostics(level.error()));
        return 1;
    }

    PROCESS_MEMORY_COUNTERS memory{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))) {
        std::println(stderr, "GetProcessMemoryInfo failed ({})", GetLastError());
        return 1;
    }

    if (!check_fighters(*level)) {
        return 1;
    }

    std::println("setup_ms,formation_ms,level_ms,ast_ms,teardown_ms,decode_ms,"
                 "validation_ms,total_ms,peak_mib,nodes");
    std::println("{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{}",
                 milliseconds(start, setup),
                 milliseconds(setup, formation),
                 milliseconds(formation, constructed_at),
                 milliseconds(constructed_at, materialized),
                 milliseconds(materialized, released),
                 milliseconds(released, decoded),
                 milliseconds(decoded, finished),
                 milliseconds(start, finished),
                 static_cast<double>(memory.PeakWorkingSetSize) / 1048576.,
                 ast->nodes.size());
    return 0;
}
