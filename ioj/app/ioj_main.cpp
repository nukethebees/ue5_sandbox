#include "ioj_main.h"

#include "app/application_error.h"
#include "app/application_errors.h"
#include "app/cli.h"
#include "app/cli_args.h"
#include "app/startup.h"
#include <ioj/profiling/executable_lifetime.h>
#include <ioj/strings.h>

#include <exception>
#include <utility>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif

namespace ioj {
auto main(int argc, char** argv) -> int {
    Strings strings;
    ApplicationErrors errors{strings};

    try {
        attach_parent_console();
        auto cli_args{parse_cli_args(argc, argv)};
        if (!cli_args) {
            return cli_args.error();
        }

        profiling::ExecutableLifetime const profiler{cli_args->profiling};
        auto directory{game_project_directory(errors)};
        if (directory) {
            run_game(std::move(*cli_args), *directory, errors);
        }
    } catch (std::exception const& error) {
        errors.fatal(ApplicationErrorKind::UnexpectedException, error.what());
    }

    errors.report();
    return errors.has_fatal() ? 1 : 0;
}
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
