#include <ioj/presentation/hud_model.h>

#include <ioj/presentation/level_presentation_systems.h>

#include <array>
#include <cassert>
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

void HudModel::initialise(sim::EntityCounts const& counts,
                          std::optional<PlayerFrame> const& player) {
    deactivate();
    tick_loop_.initialise();
    std::array const periods{settings_.player_status_update_period,
                             settings_.entity_count_update_period};
    for (auto const period : periods) {
        auto const ticks{std::ceil(period.get() * tick_loop_.tick_rate.hz())};
        update_timers_.add_started(PeriodicTickCountdown8::period_type::make(
            static_cast<PeriodicTickCountdown8::counter_type>(ticks)));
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
                       std::optional<PlayerFrame> const& player) -> HudChanges {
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
auto HudModel::tick(sim::EntityCounts const& counts, std::optional<PlayerFrame> const& player)
    -> HudChanges {
    HudChanges changes{};
    assert(player_data_.has_value() == player.has_value());
    update_timers_.tick(1);
    auto const sample_status{update_timers_.try_consume(0)};
    if (player) {
        changes.set_player_flight(
            hud_detail::replace(player_data_->aim_socket, player->middle_socket));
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
                            std::optional<PlayerFrame> const& player) -> HudChanges {
    if (!active()) {
        return {};
    }
    HudChanges changes{};
    changes.set_entity_counts(hud_detail::replace(entity_count_data_, counts));
    if (player) {
        if (!player_data_) {
            player_data_.emplace(player->health, player->middle_socket);
            changes.set_player_status(true);
            changes.set_player_flight(true);
        } else {
            changes.set_player_status(hud_detail::replace(player_data_->health, player->health));
            changes.set_player_flight(
                hud_detail::replace(player_data_->aim_socket, player->middle_socket));
        }
    }
    return changes;
}
auto HudModel::seconds_per_tick() const -> float {
    return static_cast<float>(tick_loop_.get_tick_period());
}

void LevelPresentationSystems::initialize_hud(sim::HudSettings const settings, LevelFrame& frame) {
    hud_.configure(settings);
    hud_.initialise(frame.entity_counts, frame.player);
    frame.hud = {&hud_.entity_count_data(), hud_.player_data() ? &*hud_.player_data() : nullptr};
}

void LevelPresentationSystems::update_hud(double const seconds, LevelFrame& frame) {
    auto const changes{hud_.advance(seconds, frame.entity_counts, frame.player)};
    frame.hud = {
        &hud_.entity_count_data(), hud_.player_data() ? &*hud_.player_data() : nullptr, changes};
}

}
