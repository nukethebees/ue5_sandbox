#pragma once

#include <ioj/enum_array.h>
#include <ioj/gfx/explosion_packets.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/settings/presentation.h>
#include <ioj/sim/levels/explosion_event.h>

#include <array>
#include <cstddef>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::presentation {
class ExplosionEffects {
  public:
    explicit ExplosionEffects(std::pmr::memory_resource& memory);
    void initialize(settings::Presentation const& styles, double tick_period);
    auto configurations() const -> std::span<ExplosionConfiguration const>;
    auto update(sim::SimTick completed_tick, FrameEvents const& events) -> ExplosionFrameView;

  private:
    struct Pending {
        static auto later(Pending const& left, Pending const& right) -> bool {
            return left.spawn_tick > right.spawn_tick;
        }

        sim::SimTick spawn_tick;
        ExplosionSpawn spawn;
    };

    auto add_configuration(settings::ExplosionEffect const& style) -> ExplosionStyleIndex;
    void append(sim::SimTick spawn_tick, ExplosionSpawn spawn);
    void flush_through(sim::SimTick tick);
    void prepare_capital(settings::CapitalPresentation const& capital);
    void schedule_capital(sim::SimTick death_tick, Vector3f location);

    std::array<ExplosionConfiguration, enum_count<ExplosionStyle>()> configurations_{};
    EnumArray<ExplosionStyleIndex, ExplosionStyle> styles_{};
    std::size_t configuration_count_{};
    double tick_period_{};

    struct Burst {
        sim::SimTick delay;
        Vector3f offset;
        ExplosionStyleIndex style;
    };
    std::pmr::vector<Burst> pattern_;

    std::pmr::vector<Pending> pending_;
    std::pmr::vector<ExplosionSpawn> spawns_;
    std::pmr::vector<ExplosionSpawnRange> ranges_;
};
}
