#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace ioj::simulation_benchmark {
enum class GridQueryTiming { Disabled, Enabled };
enum class TraceDetail { Full, Lightweight };

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct BenchmarkOptions {
    std::filesystem::path level_path{};
    double simulated_seconds{};
    std::uint32_t game_speed{1};
    std::optional<double> profiler_connection_timeout_seconds{};
    TraceDetail trace_detail{};
    std::optional<std::filesystem::path> stop_file{};
    std::optional<std::int32_t> fighter_stress_cap{};
    std::vector<std::int32_t> fighter_stress_caps{};
    double warmup_seconds{5.0};
    double saturation_timeout_seconds{60.0};
    std::optional<std::uint32_t> chunk_side{};
    GridQueryTiming grid_query_timing{};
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
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

[[nodiscard]] auto parse_command_line(int argc, char const* const* argv) -> CommandLineResult;
} // namespace ioj::simulation_benchmark
