#pragma once

#include <cstdio>
#include <expected>
#include <memory>
#include <string>

namespace ioj {
using CliOutputFile = std::unique_ptr<std::FILE, decltype(&std::fclose)>;

void prepare_cli_stdout();
auto open_benchmark_output(bool redirect_engine_output)
    -> std::expected<CliOutputFile, std::string>;
}
