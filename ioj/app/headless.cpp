#include "app/headless.h"

#include "app/cli_args.h"
#include <ioj/constrained_numbers.h>
#include <ioj/duration.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/s7/sources.h>
#include <ioj/sim/levels/level_compilation.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/time/sim_clock.h>

#include <memory_resource>
#include <optional>
#include <utility>

namespace ioj {
namespace {
auto compilation_error(levels::LevelCompilationErrors const& messages) -> std::string {
    std::string result;
    for (auto const& message : messages) {
        if (!result.empty()) {
            result.push_back('\n');
        }
        result.append(message);
    }
    return result;
}
}

auto run_headless(BenchmarkArgs const& args, std::string_view path)
    -> std::expected<void, std::string> {
    s7::S7Sources sources;
    auto source{s7::S7FileIndex::Invalid};
    auto definition{levels::authoring::read_script_file(
                        sources, path, std::nullopt, "level-definition", nullptr, &source)
                        .and_then([&](s7::Ast const& ast) {
                            return levels::with_source_path(
                                levels::authoring::parse_level(ast, ast.root),
                                sources.path(source));
                        })};
    if (!definition) {
        return std::unexpected{levels::format_diagnostics(definition.error())};
    }

    auto& memory{*std::pmr::new_delete_resource()};
    sim::LevelRunTiming const timing{.time_scale = PositiveFinite<double>::make(args.game_speed)};
    auto built{
        sim::make_level_simulation_init_data(*definition, sim::LevelSimInitData{}, timing, memory)};
    if (!built) {
        return std::unexpected{compilation_error(built.error())};
    }

    std::optional<sim::LevelResult> result;
    sim::LevelSim simulation{std::move(*built), result};
    if (result) {
        return {};
    }

    auto const& clock{simulation.clock()};
    auto const ticks{
        levels::compile_timer_duration(Duration::make(args.simulated_seconds), clock.tick_rate())};
    if (!ticks) {
        return std::unexpected{compilation_error(ticks.error())};
    }

    simulation.queue_level_end(*ticks);
    simulation.start();
    while (!result) {
        result = simulation.advance(clock.tick_period());
    }
    return {};
}
}
