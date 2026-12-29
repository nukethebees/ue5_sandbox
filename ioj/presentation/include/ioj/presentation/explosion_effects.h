#pragma once

#include <ioj/enum_array.h>
#include <ioj/gfx/explosion_configuration.h>
#include <ioj/gfx/explosion_frame_view.h>
#include <ioj/gfx/explosion_spawn.h>
#include <ioj/gfx/explosion_spawn_range.h>
#include <ioj/gfx/explosion_style_index.h>
#include <ioj/presentation/burst.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/settings/presentation.h>
#include <ioj/sim/sim_tick.h>
#include <ioj/virtual_array.h>

#include <array>
#include <cstddef>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
struct SimClock;
}

namespace ioj::presentation {
class ExplosionEffects {
  public:
    explicit ExplosionEffects(std::pmr::memory_resource& memory);
    void initialize(settings::Presentation const& styles, sim::SimClock const& clock);
    auto configurations() const -> std::span<ExplosionConfiguration const>;
    auto update(sim::SimClock const& clock, FrameEvents const& events) -> ExplosionFrameView;

  private:
    struct Pending {
        static auto later(Pending const& left, Pending const& right) -> bool {
            return left.spawn_tick > right.spawn_tick;
        }

        sim::SimTick spawn_tick;
        ExplosionSpawn spawn;
    };

    auto add_configuration(settings::ExplosionEffect const& style) -> ExplosionStyleIndex;
    void append(sim::SimClock const& clock, sim::SimTick spawn_tick, ExplosionSpawn spawn);
    void flush_through(sim::SimClock const& clock, sim::SimTick tick);
    void prepare_capital(sim::SimClock const& clock, settings::CapitalPresentation const& capital);
    void schedule_capital(sim::SimTick death_tick, Vector3f location);

    std::array<ExplosionConfiguration, enum_count<ExplosionStyle>()> configurations_{};
    EnumArray<ExplosionStyleIndex, ExplosionStyle> styles_{};
    std::size_t configuration_count_{};

    std::pmr::vector<Burst> pattern_;

    VirtualArray<Pending> pending_;
    VirtualArray<ExplosionSpawn> spawns_;
    std::pmr::vector<ExplosionSpawnRange> ranges_;
};
}
