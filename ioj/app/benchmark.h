#pragma once

#include "app/application_errors.h"

#include <filesystem>

namespace ioj {
struct CliArgs;
class StartupTimings;

auto run_game_benchmark(CliArgs args,
                        std::filesystem::path const& project_directory,
                        ApplicationErrors& errors,
                        StartupTimings& timings) -> ApplicationResult;
}
