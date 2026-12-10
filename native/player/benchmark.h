#pragma once

#include "player/application_errors.h"

#include <filesystem>

namespace ioj {
struct CliArgs;
class StartupTimings;

auto run_player_benchmark(CliArgs args,
                          std::filesystem::path const& project_directory,
                          ApplicationErrors& errors,
                          StartupTimings& timings) -> ApplicationResult;
}
