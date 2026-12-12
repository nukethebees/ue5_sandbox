#include <ioj/presentation/explosions.h>

#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>

namespace ioj::presentation {
Explosions::Explosions(std::pmr::memory_resource& memory)
    : pending_{&memory}
    , spawns_{&memory}
    , ranges_{&memory} {}

void Explosions::initialize(settings::Presentation const& styles, double tick_period) {
    tick_period_ = tick_period;
    capital_ = styles.capital_ships;
    player_style_ = add_configuration(styles.player_ship.death_explosion);
    fighter_style_ = add_configuration(styles.fighters.death_explosion);
    turret_style_ = add_configuration(styles.turrets.death_explosion);
    capital_burst_style_ = add_configuration(capital_.small_death_explosion);
    capital_finale_style_ = add_configuration(capital_.main_death_explosion);
    mine_style_ = add_configuration(styles.mine_explosion);
    missile_style_ = add_configuration(styles.missile_explosion);
}

auto Explosions::configurations() const -> std::span<ExplosionConfiguration const> {
    return {configurations_.data(), configuration_count_};
}

auto Explosions::add_configuration(settings::ExplosionEffect const& style) -> ExplosionStyleIndex {
    if (!is_explosion_enabled(style)) {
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

void Explosions::append(sim::SimTick spawn_tick, ExplosionSpawn spawn) {
    if (!spawn.configuration.is_valid()) {
        return;
    }

    auto const spawn_time{
        static_cast<float>(static_cast<double>(spawn_tick.value()) * tick_period_)};
    spawns_.push_back(spawn);
    if (ranges_.empty() || ranges_.back().spawn_time != spawn_time) {
        ranges_.push_back({spawns_.size(), spawn_time});
    } else {
        ranges_.back().end = spawns_.size();
    }
}

void Explosions::flush_through(sim::SimTick tick) {
    while (!pending_.empty() && pending_.front().spawn_tick <= tick) {
        std::pop_heap(pending_.begin(), pending_.end(), Pending::later);
        auto const entry{pending_.back()};
        pending_.pop_back();
        append(entry.spawn_tick, entry.spawn);
    }
}

void Explosions::schedule(sim::SimTick death_tick, double delay, ExplosionSpawn spawn) {
    auto const rounded{std::ceil(delay / tick_period_)};
    using Tick = sim::SimTick::value_type;
    if (rounded >= std::ldexp(1.0, std::numeric_limits<Tick>::digits)) {
        return;
    }

    auto const ticks{static_cast<Tick>(rounded)};
    if (ticks > std::numeric_limits<Tick>::max() - death_tick.value()) {
        return;
    }

    pending_.push_back({sim::SimTick{death_tick.value() + ticks}, spawn});
    std::push_heap(pending_.begin(), pending_.end(), Pending::later);
}

void Explosions::schedule_capital(sim::SimTick death_tick, Vector3f location) {
    auto const count{capital_.n_small_explosions};
    double const interval{capital_.time_between_explosions};
    if (capital_burst_style_.is_valid()) {
        auto const radius{std::max(capital_.small_death_explosion.radius,
                                   capital_.main_death_explosion.radius * 0.5f)};
        std::uniform_real_distribution<float> sample{-1.f, 1.f};
        for (std::int32_t index{}; index < count; ++index) {
            Vector3f offset;
            do {
                offset = {sample(random_), sample(random_), sample(random_)};
            } while (size_squared(offset) > 1.f);
            schedule(death_tick,
                     interval * static_cast<double>(index),
                     {location + offset * radius, capital_burst_style_});
        }
    }

    if (capital_finale_style_.is_valid()) {
        auto const delay{count > 0 ? interval * static_cast<double>(count - 1) +
                                         capital_.large_explosion_delay
                                   : 0.0};
        schedule(death_tick, delay, {location, capital_finale_style_});
    }
}

auto Explosions::update(sim::SimTick completed_tick, FrameEvents const& events)
    -> ExplosionFrameView {
    spawns_.clear();
    ranges_.clear();

    flush_through(events.base_tick);
    auto tick{events.base_tick.value()};
    std::size_t death_index{};
    std::size_t explosion_index{};
    for (auto const& counts : events.ticks) {
        auto const death_tick{sim::SimTick{++tick}};
        for (; death_index < counts.deaths; ++death_index) {
            auto const location{events.death_locations[death_index]};
            using enum sim::EntityType;
            switch (events.victims[death_index].entity_type()) {
                case Mine:
                    break;
                case PlayerShip:
                    append(death_tick, {location, player_style_});
                    break;
                case Fighter:
                    append(death_tick, {location, fighter_style_});
                    break;
                case Turret:
                    append(death_tick, {location, turret_style_});
                    break;
                case CapitalShip:
                    schedule_capital(death_tick, location);
                    break;
            }
        }
        for (; explosion_index < counts.explosions; ++explosion_index) {
            auto const& event{events.explosions[explosion_index]};
            auto const style{event.style == sim::ExplosionStyle::Mine ? mine_style_
                                                                      : missile_style_};
            append(death_tick, {event.location, style});
        }
        flush_through(death_tick);
    }
    flush_through(completed_tick);

    return {static_cast<float>(static_cast<double>(completed_tick.value()) * tick_period_),
            spawns_,
            ranges_};
}
}
