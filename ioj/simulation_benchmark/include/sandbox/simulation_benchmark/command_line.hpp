#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>

namespace CLI {
class App;
}

namespace ioj::simulation_benchmark {
enum class BenchmarkMode { Standard, FighterStress };

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct BenchmarkOptions {
    std::filesystem::path level_path{};
    std::FILE* output{stdout};
    double simulated_seconds{};
    std::uint32_t game_speed{1};
    std::optional<double> profiler_connection_timeout_seconds{};
    BenchmarkMode mode{BenchmarkMode::Standard};
    double warmup_seconds{5.0};
    double saturation_timeout_seconds{60.0};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct CommandLineResult {
    std::optional<BenchmarkOptions> options{};
    std::string standard_output{};
    std::string standard_error{};
    int exit_code{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
    bool profiling{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto add_benchmark_command(CLI::App& app, BenchmarkOptions& options) -> CLI::App*;
auto validate_benchmark_options(BenchmarkOptions const& options, CLI::App const& benchmark)
    -> std::string;
[[nodiscard]] auto parse_command_line(int argc, char const* const* argv) -> CommandLineResult;
} // namespace ioj::simulation_benchmark
