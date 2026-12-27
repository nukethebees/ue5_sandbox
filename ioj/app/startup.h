#pragma once

#include "app/application_errors.h"

namespace ioj {
struct CliArgs;

auto run_game(CliArgs args, ApplicationErrors& errors) -> ApplicationResult;
}
