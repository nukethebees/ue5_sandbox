#pragma once

#include "app/application_errors.h"

#include <expected>
#include <string_view>

namespace ioj {
struct CliArgs;

auto game_project_directory(ApplicationErrors& errors) noexcept
    -> std::expected<std::string_view, ErrorHandle>;
void run_game(CliArgs args, std::string_view project_directory, ApplicationErrors& errors);
}
