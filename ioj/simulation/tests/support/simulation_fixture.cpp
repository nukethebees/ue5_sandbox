#include "simulation_fixture.h"

#include "../../../level_authoring/tests/module_fixture.h"
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/sim/levels/simulation_settings.h>

namespace ioj::sim::tests {
auto make_fixture() -> SimulationFixture {
    static auto const settings{levels::authoring::tests::load_settings()};

    SimulationFixture fixture;
    ValidCollisionGridSpec const grid{{{64, 64, 5}, {31250.f, 31250.f, 20000.f}}};
    apply_settings(settings, grid, fixture.data);
    apply_settings(settings, fixture.player);
    return fixture;
}
} // namespace ioj::sim::tests
