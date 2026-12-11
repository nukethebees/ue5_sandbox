#include <sandbox/simulation_benchmark/command_line.hpp>

#include <CLI/CLI.hpp>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>

namespace ioj::simulation_benchmark {
auto add_benchmark_command(CLI::App& app, BenchmarkOptions& options) -> CLI::App* {
    auto* const command{
        app.add_subcommand("benchmark", "Benchmark an S7 level for a fixed simulation duration")
            ->fallthrough()};
    command->add_option("--level", options.level_path, "Lisp level file")->required();
    command->add_option("--seconds", options.simulated_seconds, "In-game seconds to simulate")
        ->required()
        ->check(CLI::PositiveNumber);
    command
        ->add_option("--game-speed", options.game_speed, "Requested initial simulation time scale")
        ->check(CLI::PositiveNumber);
    command->add_option("--chunk-side", options.chunk_side, "Collision chunk side in logical cells")
        ->check(CLI::IsMember({16, 32}));
    command->add_flag_function(
        "--time-grid-queries",
        [&options](std::int64_t count) {
            options.grid_query_timing = count > 0 ? GridQueryTiming::Enabled : GridQueryTiming::Disabled;
        },
        "Record collision query counts and time");
    command
        ->add_option("--wait-for-profiler",
                     options.profiler_connection_timeout_seconds,
                     "Wait for a profiler connection before timing, up to this many seconds")
        ->check(CLI::PositiveNumber);
    command->add_option("--stop-file", options.stop_file, "Stop when this file appears");
    command
        ->add_option("--fighter-stress-cap",
                     options.fighter_stress_cap,
                     "Use the production fighter cap and require exact steady-state saturation")
        ->check(CLI::PositiveNumber);
    command
        ->add_option("--fighter-stress-caps",
                     options.fighter_stress_caps,
                     "Run one fighter stress benchmark for each cap in this process")
        ->expected(1, -1)
        ->delimiter(',')
        ->check(CLI::PositiveNumber);
    command->add_option(
        "--warmup-seconds", options.warmup_seconds, "Post-saturation simulated warm-up seconds");
    command
        ->add_option("--saturation-timeout-seconds",
                     options.saturation_timeout_seconds,
                     "Maximum simulated seconds allowed to reach the fighter cap")
        ->check(CLI::PositiveNumber);

    return command;
}

auto validate_benchmark_options(BenchmarkOptions const& options, CLI::App const& benchmark)
    -> std::string {
    if (!std::isfinite(options.simulated_seconds)) {
        return "--seconds must be finite\n";
    }
    if (options.profiler_connection_timeout_seconds.has_value() &&
        !std::isfinite(*options.profiler_connection_timeout_seconds)) {
        return "--wait-for-profiler must be finite\n";
    }
    if (!std::isfinite(options.warmup_seconds) || options.warmup_seconds < 0.0) {
        return "--warmup-seconds must be finite and non-negative\n";
    }
    if (!std::isfinite(options.saturation_timeout_seconds)) {
        return "--saturation-timeout-seconds must be finite\n";
    }
    if (options.fighter_stress_cap.has_value() && !options.fighter_stress_caps.empty()) {
        return "--fighter-stress-cap and --fighter-stress-caps are mutually "
               "exclusive\n";
    }
    for (auto const cap : options.fighter_stress_caps) {
        if (std::ranges::count(options.fighter_stress_caps, cap) > 1) {
            return "--fighter-stress-caps must contain unique values\n";
        }
    }
    if (!options.fighter_stress_cap.has_value() && options.fighter_stress_caps.empty() &&
        (benchmark.count("--warmup-seconds") > 0 ||
         benchmark.count("--saturation-timeout-seconds") > 0)) {
        return "--warmup-seconds and --saturation-timeout-seconds require "
               "--fighter-stress-cap or --fighter-stress-caps\n";
    }
    return {};
}

auto parse_command_line(int const argc, char const* const* argv) -> CommandLineResult {
    BenchmarkOptions options;
    CLI::App app{"Isle of Jebbers headless player"};
    app.require_subcommand(1, 1);
    std::string display_mode;
    app.add_option("--display-mode", display_mode, "Select headless display")
        ->check(CLI::IsMember({"headless"}));
    auto* const benchmark{add_benchmark_command(app, options)};
    benchmark->get_option("--level")->check(CLI::ExistingFile);

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        app.parse(argc, argv);
    } catch (CLI::ParseError const& error) {
        std::ostringstream standard_output;
        std::ostringstream standard_error;
        auto const exit_code{app.exit(error, standard_output, standard_error)};
        return {.standard_output = standard_output.str(),
                .standard_error = standard_error.str(),
                .exit_code = exit_code};
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

    if (auto error{validate_benchmark_options(options, *benchmark)}; !error.empty()) {
        return {.standard_error = std::move(error), .exit_code = 2};
    }
    return {.options = std::move(options)};
}
} // namespace ioj::simulation_benchmark
