#include "app/cli_args.h"
#include "app/headless.h"
#include <ioj/profiling/executable_lifetime.h>

#include <cstdio>
#include <print>

auto main(int argc, char** argv) -> int {
    auto args{ioj::parse_cli_args(argc, argv, ioj::CliTarget::Headless)};
    if (!args) {
        return args.error();
    }

    ioj::profiling::ExecutableLifetime const profiler{args->profiling};
    auto const path{args->files.path(args->benchmark.level_path)};
    if (auto result{ioj::run_headless(args->benchmark, path)}; !result) {
        std::println(stderr, "{}", result.error());
        return 1;
    }
    return 0;
}
