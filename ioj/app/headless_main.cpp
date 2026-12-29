#include <ioj/profiling/executable_lifetime.h>

#include <sandbox/simulation_benchmark/benchmark_runner.hpp>
#include <sandbox/simulation_benchmark/command_line.hpp>

#include <cstdio>
#include <print>

auto main(int argc, char** argv) -> int {
    using namespace ioj::simulation_benchmark;
    auto arguments{parse_command_line(argc, argv)};
    if (!arguments.options) {
        std::print(stdout, "{}", arguments.standard_output);
        std::print(stderr, "{}", arguments.standard_error);
        return arguments.exit_code;
    }

    ioj::profiling::ExecutableLifetime const profiler{arguments.profiling};
    return run_headless(*arguments.options);
}
