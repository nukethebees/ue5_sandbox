#pragma once
#include <ioj/levels/team.h>
#include <ioj/sim/levels/run_end_reason.h>
#include <ioj/sim/levels/terminal_event.h>

#include <optional>
namespace ioj::sim {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelResult {
    TerminalEvent terminal;
    std::optional<Team> winner;
    RunEndReason reason;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
