#pragma once

#include "app/application_errors.h"

#include <expected>
#include <filesystem>

namespace ioj {
struct CliArgs;
class StartupTimings;

auto game_project_directory(ApplicationErrors& errors)
    -> std::expected<std::filesystem::path, ErrorHandle>;
auto run_game(CliArgs args,
              std::filesystem::path const& project_directory,
              ApplicationErrors& errors,
              StartupTimings& timings) -> ApplicationResult;
}
