#include "app/application_errors.h"
#include "app/cli_args.h"
#include "app/startup.h"

#include <exception>
#include <utility>

auto main(int argc, char** argv) -> int {
    using namespace ioj;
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

        if (auto result{run_game(std::move(*cli_args), errors)}; !result) {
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
