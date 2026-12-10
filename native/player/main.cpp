#include "player/application_errors.h"
#include "player/benchmark.h"
#include "player/cli.h"
#include "player/cli_args.h"
#include "player/startup.h"
#include "player/startup_timings.h"
#include <ioj/build_configuration.h>

#include <exception>
#include <utility>

auto main(int argc, char** argv) -> int {
    using namespace ioj;
    auto const main_entry{shipping ? StartupTimings::Clock::time_point{}
                                   : StartupTimings::Clock::now()};
    ApplicationErrors errors;
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        auto cli_args{parse_cli_args(argc, argv)};
        if (!cli_args) {
            return cli_args.error();
        }

        if (cli_args->command == CliCommand::Benchmark || cli_args->command == CliCommand::Reset) {
            prepare_cli_stdout();
        }

        StartupTimings timings{main_entry, !cli_args->startup_trace.empty()};
        timings.mark("Parse command line");
        auto directory{player_project_directory(errors)};
        if (!directory) {
            errors.print_fatal(directory.error());
            return 1;
        }
        auto const run{cli_args->command == CliCommand::Benchmark ? run_player_benchmark
                                                                  : run_player};
        if (auto result{run(std::move(*cli_args), *directory, errors, timings)}; !result) {
            errors.print_fatal(result.error());
            return 1;
        }

        return 0;
    } catch (std::exception const& error) {
        errors.print_fatal(errors.add(ApplicationError::UnexpectedException, error.what()));
        return 1;
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
