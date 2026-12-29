#include "app/benchmark.h"

#include "app/application_error.h"
#include "app/cli_args.h"
#include "app/startup.h"
#include "app/windows/system.h"
#include <ioj/settings/launch_display_mode.h>
#include <ioj/system_error_message.h>

#include <sandbox/simulation_benchmark/benchmark_runner.hpp>

#include <fcntl.h>
#include <io.h>
#include <processthreadsapi.h>

#include <bit>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <utility>

namespace ioj {
namespace {
using CliOutputFile = std::unique_ptr<std::FILE, decltype(&std::fclose)>;

auto open_benchmark_output(bool redirect_engine_output)
    -> std::expected<CliOutputFile, std::string> {
    // The GUI subsystem can inherit a valid Win32 output handle even when its CRT stream is
    // unbound.
    auto const process{GetCurrentProcess()};
    HANDLE output{};
    if (!DuplicateHandle(process,
                         GetStdHandle(STD_OUTPUT_HANDLE),
                         process,
                         &output,
                         0,
                         FALSE,
                         DUPLICATE_SAME_ACCESS)) {
        return std::unexpected{system_error_message("DuplicateHandle(stdout)", GetLastError())};
    }

    auto const descriptor{
        _open_osfhandle(reinterpret_cast<std::intptr_t>(output), _O_WRONLY | _O_BINARY)};
    if (descriptor < 0) {
        auto const error{std::error_code{errno, std::generic_category()}.message()};
        CloseHandle(output);
        return std::unexpected{"Opening benchmark stdout: " + error};
    }
    CliOutputFile result{_fdopen(descriptor, "wb"), &std::fclose};
    if (!result) {
        auto const error{std::error_code{errno, std::generic_category()}.message()};
        _close(descriptor);
        return std::unexpected{"Opening benchmark result stream: " + error};
    }

    if (redirect_engine_output) {
        // Unreal's feedback context uses CRT stdout. Its Windows console device uses the process
        // handle.
        if (_fileno(stderr) >= 0 && _fileno(stdout) >= 0) {
            if (_dup2(_fileno(stderr), _fileno(stdout)) != 0) {
                return std::unexpected{"Redirecting engine stdout: " +
                                       std::error_code{errno, std::generic_category()}.message()};
            }
        } else {
            std::FILE* sink{};
            if (freopen_s(&sink, "NUL", "w", stdout) != 0) {
                return std::unexpected{"Opening engine log sink: " +
                                       std::error_code{errno, std::generic_category()}.message()};
            }
        }
        auto const engine_output{std::bit_cast<HANDLE>(_get_osfhandle(_fileno(stdout)))};
        if (!SetStdHandle(STD_OUTPUT_HANDLE, engine_output)) {
            return std::unexpected{
                system_error_message("SetStdHandle(engine stdout)", GetLastError())};
        }
    }
    return result;
}

}

auto run_game_benchmark(CliArgs args,
                        std::filesystem::path const& project_directory,
                        ApplicationErrors& errors,
                        StartupTimings& timings) -> ApplicationResult {
    auto output{open_benchmark_output(args.launch_display_mode != LaunchDisplayMode::Headless)};
    if (!output) {
        return std::unexpected{
            errors.add(ApplicationError::LocateFiles, std::move(output.error()))};
    }

    args.benchmark.output = output->get();
    auto& path{args.benchmark.level_path};
    path = std::filesystem::is_regular_file(path) ? std::filesystem::absolute(path)
                                                  : project_directory / path;
    if (args.launch_display_mode == LaunchDisplayMode::Headless) {
        if (simulation_benchmark::run_headless(args.benchmark) != 0) {
            return std::unexpected{
                errors.add(ApplicationError::LoadLevel, "Headless benchmark failed")};
        }
        return {};
    }
    return run_game(std::move(args), project_directory, errors, timings);
}
}
