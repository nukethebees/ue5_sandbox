#pragma once

#include <expected>
#include <string>
#include <string_view>

namespace ioj {
struct BenchmarkArgs;

auto run_headless(BenchmarkArgs const& args, std::string_view path)
    -> std::expected<void, std::string>;
}
