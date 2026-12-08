#include <sandbox/simulation_benchmark/benchmark_runner.hpp>
#include <sandbox/simulation_benchmark/command_line.hpp>

#include <iostream>

auto main(int argc, char** argv) -> int {
    using namespace ioj::simulation_benchmark;
    auto arguments{parse_command_line(argc, argv)};
    if (!arguments.options) {
        std::cout << arguments.standard_output;
        std::cerr << arguments.standard_error;
        return arguments.exit_code;
    }

    return run_headless(*arguments.options);
}
