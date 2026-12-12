#pragma once

#include <ioj/gfx/explosion_packets.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/settings/presentation.h>
#include <ioj/sim/levels/explosion_event.h>

#include <array>
#include <cstddef>
#include <memory_resource>
#include <random>
#include <span>
#include <vector>

namespace ioj::presentation {
class Explosions {
  public:
    explicit Explosions(std::pmr::memory_resource& memory);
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
    void schedule(sim::SimTick death_tick, double delay, ExplosionSpawn spawn);
    void schedule_capital(sim::SimTick death_tick, Vector3f location);

    std::array<ExplosionConfiguration, 7> configurations_{};
    std::array<ExplosionStyleIndex, sim::explosion_config_count> blast_styles_{};
    std::size_t configuration_count_{};
    ExplosionStyleIndex player_style_{};
    ExplosionStyleIndex fighter_style_{};
    ExplosionStyleIndex turret_style_{};
    ExplosionStyleIndex capital_burst_style_{};
    ExplosionStyleIndex capital_finale_style_{};
    settings::CapitalPresentation capital_{};
    double tick_period_{};
    std::minstd_rand random_{};

    std::pmr::vector<Pending> pending_;
    std::pmr::vector<ExplosionSpawn> spawns_;
    std::pmr::vector<ExplosionSpawnRange> ranges_;
};
}
