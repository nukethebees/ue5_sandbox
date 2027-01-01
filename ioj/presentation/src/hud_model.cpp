#include <ioj/presentation/hud_model.h>

#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/player/sim.h>

#include <array>
#include <cmath>

namespace ioj::presentation {
namespace hud_detail {
template <typename T>
auto replace(T& current, T const& next) -> bool {
    auto const changed{current != next};
    current = next;
    return changed;
}
}

auto sample_player_hud(sim::LevelSim const& simulation) -> std::optional<PlayerHudData> {
    auto const* player{simulation.player_ship_simulation()};
    auto const& tables{simulation.entity_tables()};
    if (!player || !player->is_alive(tables)) {
        return std::nullopt;
    }

    constexpr auto type{sim::EntityType::PlayerShip};
    RigidTransform3f const transform{tables.orientations(type)[0], tables.locations(type)[0]};
    return PlayerHudData{.health = player->health(tables),
                         .aim_socket =
                             player->middle_socket() * player->body_transform() * transform};
}

void HudModel::initialise(sim::EntityCounts const& counts,
                          std::optional<PlayerHudData> const& player) {
    deactivate();
    tick_loop_.initialise();
    std::array const periods{settings_.player_status_update_period,
                             settings_.entity_count_update_period};
    for (auto const period : periods) {
        auto const ticks{std::ceil(period.get() * tick_loop_.tick_rate.hz())};
        update_timers_.add_started(sim::HudUpdateTimers::period_type::make(
            static_cast<sim::HudUpdateTimers::counter_type>(ticks)));
    }
    force_sample(counts, player);
}
void HudModel::deactivate() {
    update_timers_.reset();
    entity_count_data_ = {};
    player_data_.reset();
}
auto HudModel::advance(double const delta_seconds,
                       sim::EntityCounts const& counts,
                       std::optional<PlayerHudData> const& player) -> HudChanges {
    HudChanges changes{};
    if (!active()) {
        return changes;
    }
    tick_loop_.add_time(delta_seconds);
    while (tick_loop_.try_tick()) {
        auto const next{tick(counts, player)};
        changes = HudChanges::from_raw(changes.raw_value() | next.raw_value());
    }
    return changes;
}
auto HudModel::tick(sim::EntityCounts const& counts, std::optional<PlayerHudData> const& player)
    -> HudChanges {
    HudChanges changes{};
    update_timers_.tick(1);
    auto const sample_status{update_timers_.try_consume(0)};
    if (player) {
        changes.set_player_flight(
            hud_detail::replace(player_data_->aim_socket, player->aim_socket));
        if (sample_status) {
            changes.set_player_status(hud_detail::replace(player_data_->health, player->health));
        }
    }
    if (update_timers_.try_consume(1)) {
        changes.set_entity_counts(hud_detail::replace(entity_count_data_, counts));
    }
    return changes;
}
auto HudModel::force_sample(sim::EntityCounts const& counts,
                            std::optional<PlayerHudData> const& player) -> HudChanges {
    if (!active()) {
        return {};
    }
    HudChanges changes{};
    changes.set_entity_counts(hud_detail::replace(entity_count_data_, counts));
    if (player) {
        if (!player_data_) {
            player_data_ = player;
            changes.set_player_status(true);
            changes.set_player_flight(true);
        } else {
            changes.set_player_status(hud_detail::replace(player_data_->health, player->health));
            changes.set_player_flight(
                hud_detail::replace(player_data_->aim_socket, player->aim_socket));
        }
    }
    return changes;
}
}
