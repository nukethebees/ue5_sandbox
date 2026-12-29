#include "app/application_error.h"
#include "app/application_errors.h"
#include "app/benchmark.h"
#include "app/cli.h"
#include "app/cli_args.h"
#include "app/startup.h"
#include "app/startup_timings.h"
#include <ioj/build_configuration.h>
#include <ioj/profiling/executable_lifetime.h>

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
        attach_parent_console();
        auto cli_args{parse_cli_args(argc, argv)};
        if (!cli_args) {
            return cli_args.error();
        }

        profiling::ExecutableLifetime const profiler{cli_args->profiling};
        StartupTimings timings{main_entry, !cli_args->startup_trace.empty()};
        timings.mark("Parse command line");
        auto directory{game_project_directory(errors)};
        if (directory) {
            auto const run{cli_args->command == CliCommand::Benchmark ? run_game_benchmark
                                                                      : run_game};
            run(std::move(*cli_args), *directory, errors, timings);
        }
    } catch (std::exception const& error) {
        errors.fatal(ApplicationErrorKind::UnexpectedException, error.what());
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    return errors.report_pending() ? 0 : 1;
}
