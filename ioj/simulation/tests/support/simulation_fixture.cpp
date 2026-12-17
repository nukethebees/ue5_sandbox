#include "simulation_fixture.h"

#include "../../../level_authoring/tests/module_fixture.h"
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/levels/simulation_settings.h>

#include <stdexcept>

namespace ioj::sim::tests {
auto make_fixture() -> SimulationFixture {
    static auto const settings{[] {
        auto const loaded{levels::authoring::tests::load_settings()};
        if (!loaded) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
            throw std::runtime_error{levels::format_diagnostics(loaded.error())};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        }
        return *loaded;
    }()};

    SimulationFixture fixture;
    apply_settings(settings, fixture.data);
    apply_settings(settings, fixture.player);
    fixture.data.lasers.n_preallocated_instances = ::ioj::NonNegative<std::int32_t>::make(256);
    fixture.data.collision.grid_spec =
        collision::ValidCollisionGridSpec{{{64, 64, 5}, {31250.f, 31250.f, 20000.f}}};
    fixture.data.tick_memory_capacity_bytes = 4 * 1024 * 1024;
    fixture.data.phase_memory_capacity_bytes = 4 * 1024 * 1024;
    return fixture;
}
} // namespace ioj::sim::tests
