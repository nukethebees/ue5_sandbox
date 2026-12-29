#pragma once

#include <expected>
#include <string>

namespace ioj {
struct BenchmarkArgs;

auto run_headless(BenchmarkArgs const& args) -> std::expected<void, std::string>;
}
