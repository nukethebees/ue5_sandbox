#include <ioj/presentation/explosion_effects.h>

#include <ioj/duration.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/levels/simulation_frame_events.h>
#include <ioj/sim/tick_count.h>
#include <ioj/sim/time/sim_clock.h>
#include <ioj/sim/time/sim_time.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>

namespace ioj::presentation {
void ExplosionEffects::initialize(settings::Presentation const& styles,
                                  sim::SimClock const& clock) {
    configuration_count_ = 0;
    pattern_.clear();
    pending_.clear();
    styles_[ExplosionStyle::PlayerDeath] = add_configuration(styles.player_ship.death_explosion);
    styles_[ExplosionStyle::FighterDeath] = add_configuration(styles.fighters.death_explosion);
    styles_[ExplosionStyle::TurretDeath] = add_configuration(styles.turrets.death_explosion);
    styles_[ExplosionStyle::CapitalBurst] =
        add_configuration(styles.capital_ships.small_death_explosion);
    styles_[ExplosionStyle::CapitalFinale] =
        add_configuration(styles.capital_ships.main_death_explosion);
    styles_[ExplosionStyle::Mine] = add_configuration(styles.mine_explosion);
    styles_[ExplosionStyle::Missile] = add_configuration(styles.missile_explosion);
    prepare_capital(clock, styles.capital_ships);
}

auto ExplosionEffects::configurations() const -> std::span<ExplosionConfiguration const> {
    return {configurations_.data(), configuration_count_};
}

auto ExplosionEffects::add_configuration(settings::ExplosionEffect const& style)
    -> ExplosionStyleIndex {
    if (!style.is_enabled()) {
        return {};
    }
    auto const packed{pack_explosion_configuration(style)};
    auto const existing{configurations()};
    auto const found{std::ranges::find(existing, packed)};
    if (found != existing.end()) {
        return ExplosionStyleIndex{static_cast<std::uint32_t>(found - existing.begin())};
    }

    assert(configuration_count_ < configurations_.size());
    configurations_[configuration_count_] = packed;
    return ExplosionStyleIndex{static_cast<std::uint32_t>(configuration_count_++)};
}

void ExplosionEffects::append(sim::SimClock const& clock,
                              sim::SimTick spawn_tick,
                              ExplosionSpawn spawn) {
    if (!spawn.configuration.is_valid()) {
        return;
    }

    auto const spawn_time{
        static_cast<float>(sim::simulation_time(spawn_tick, clock.tick_period()))};
    spawns_.push_back(spawn);
    if (ranges_.empty() || ranges_[ranges_.size() - 1].spawn_time != spawn_time) {
        ranges_.push_back({spawns_.size(), spawn_time});
    } else {
        ranges_[ranges_.size() - 1].end = spawns_.size();
    }
}

void ExplosionEffects::flush_through(sim::SimClock const& clock, sim::SimTick tick) {
    while (!pending_.empty() && pending_[0].spawn_tick <= tick) {
        std::pop_heap(pending_.begin(), pending_.end(), Pending::later);
        auto const entry{pending_[pending_.size() - 1]};
        pending_.remove_suffix(1);
        append(clock, entry.spawn_tick, entry.spawn);
    }
}

void ExplosionEffects::schedule_capital(sim::SimTick death_tick, Vector3f location) {
    for (auto const& burst : pattern_) {
        if (burst.delay.value() >
            std::numeric_limits<sim::SimTick::value_type>::max() - death_tick.value()) {
            break;
        }
        pending_.push_back({sim::SimTick{death_tick.value() + burst.delay.value()},
                            {location + burst.offset, burst.style}});
        std::push_heap(pending_.begin(), pending_.end(), Pending::later);
    }
}

void ExplosionEffects::prepare_capital(sim::SimClock const& clock,
                                       settings::CapitalPresentation const& capital) {
    auto const add_burst{[this, &clock](double delay, Vector3f offset, ExplosionStyleIndex style) {
        auto const ticks{
            sim::try_duration_to_tick_period(clock.tick_rate(), Duration::make(delay))};
        if (ticks) {
            pattern_.push_back({sim::TickCount{ticks->get()}, offset, style});
        }
    }};
    std::minstd_rand random;
    auto const count{capital.n_small_explosions};
    double const interval{capital.time_between_explosions};
    if (styles_[ExplosionStyle::CapitalBurst].is_valid()) {
        auto const radius{std::max(capital.small_death_explosion.radius,
                                   capital.main_death_explosion.radius * 0.5f)};
        std::uniform_real_distribution<float> sample{-1.f, 1.f};
        for (std::int32_t index{}; index < count; ++index) {
            Vector3f offset;
            do {
                offset = {sample(random), sample(random), sample(random)};
            } while (size_squared(offset) > 1.f);
            add_burst(interval * static_cast<double>(index),
                      offset * radius,
                      styles_[ExplosionStyle::CapitalBurst]);
        }
    }

    if (styles_[ExplosionStyle::CapitalFinale].is_valid()) {
        auto const delay{count > 0 ? interval * static_cast<double>(count - 1) +
                                         capital.large_explosion_delay
                                   : 0.0};
        add_burst(delay, {}, styles_[ExplosionStyle::CapitalFinale]);
    }
}

auto ExplosionEffects::update(sim::SimClock const& clock, sim::SimulationFrameEvents const& events)
    -> ExplosionFrameView {
    spawns_.clear();
    ranges_.clear();

    flush_through(clock, events.base_tick);
    auto tick{events.base_tick.value()};
    std::size_t death_index{};
    std::size_t explosion_index{};
    auto const* locations{events.deaths.locations()};
    auto const* victims{events.deaths.victims()};
    for (auto const& counts : events.ticks) {
        auto const death_tick{sim::SimTick{++tick}};
        for (; death_index < counts.deaths; ++death_index) {
            auto const location{locations[death_index]};
            using enum sim::EntityType;
            switch (victims[death_index].entity_type()) {
                case Missile:
                case Mine:
                    break;
                case PlayerShip:
                    append(clock, death_tick, {location, styles_[ExplosionStyle::PlayerDeath]});
                    break;
                case Fighter:
                    append(clock, death_tick, {location, styles_[ExplosionStyle::FighterDeath]});
                    break;
                case Turret:
                    append(clock, death_tick, {location, styles_[ExplosionStyle::TurretDeath]});
                    break;
                case CapitalShip:
                    schedule_capital(death_tick, location);
                    break;
            }
        }
        for (; explosion_index < counts.explosions; ++explosion_index) {
            auto const& event{events.explosions[explosion_index]};
            auto const style{
                styles_[event.configuration == sim::BlastKind::Mine ? ExplosionStyle::Mine
                                                                    : ExplosionStyle::Missile]};
            append(clock, death_tick, {event.location, style});
        }
        flush_through(clock, death_tick);
    }
    flush_through(clock, clock.get_completed_ticks());

    return {static_cast<float>(clock.simulation_time()), spawns_, ranges_};
}
}
