#include "simulation_fixture.h"

#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/sim/levels/simulation_settings.h>

#include <filesystem>
#include <stdexcept>

namespace ioj::sim::tests {
auto make_fixture() -> SimulationFixture {
    static auto const settings{[] {
        auto const script_root{std::filesystem::path{IOJ_PROJECT_SOURCE_DIR} / "LevelScripts"};
        auto const loaded{levels::authoring::DefinitionReader{script_root}.read_settings_file(
            script_root / "Settings/level-defaults.scm")};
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
    fixture.data.collision.grid_spec.dimensions = {64, 64, 5};
    fixture.data.collision.grid_spec.cell_dimensions = {31250.f, 31250.f, 20000.f};
    fixture.data.tick_memory_capacity_bytes = 4 * 1024 * 1024;
    fixture.data.phase_memory_capacity_bytes = 4 * 1024 * 1024;
    return fixture;
}
} // namespace ioj::sim::tests
