#pragma once
#include <ioj/levels/team.h>
#include <ioj/sim/levels/run_end_reason.h>
#include <ioj/sim/sim_tick.h>

#include <optional>
namespace ioj::sim {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelResult {
    SimTick tick;
    std::optional<Team> winner;
    RunEndReason reason;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
