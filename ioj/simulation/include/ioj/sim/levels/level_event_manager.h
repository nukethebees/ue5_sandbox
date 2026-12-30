#pragma once

#include <ioj/index_span.h>
#include <ioj/levels/logic_payloads.h>
#include <ioj/sim/fighters/fighter_spawn_queue.h>
#include <ioj/sim/levels/change_points_events.h>
#include <ioj/sim/levels/event_handle.h>
#include <ioj/sim/levels/event_trigger.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_spawn_tables.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/start_timer_event.h>
#include <ioj/team_array.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <optional>
#include <span>

namespace ioj::sim {
class ConditionManager;
class LevelSpawnManager;
class Timers;
struct SimClock;
struct LevelSpawnContext;

class LevelEventManager {
  public:
    using TriggerIndex = std::uint32_t;

    /* **************************************** */
    // Definitions
    /* **************************************** */
    void add_spawn_group(EntityType type, std::int32_t offset, std::int32_t count) noexcept;
    auto add_spawn_event(IndexSpan groups) noexcept -> EventHandle;
    auto add_start_timer_event(StartTimerEvent event) noexcept -> EventHandle;
    auto add_change_points_event(levels::ChangePointsEffect effect) noexcept -> EventHandle;
    auto change_points_event(EventHandle event) const noexcept -> levels::ChangePointsEffect {
        auto const index{event.change_points()};
        return {.team = change_points_events_.teams()[index],
                .delta = change_points_events_.deltas()[index]};
    }

    void add_trigger(ExprHandle condition, std::span<EventHandle const> events) noexcept;
    auto spawn_count() const noexcept -> std::uint32_t {
        return fighter_spawns_.size() + capital_spawns_.size() + turret_spawns_.size();
    }

    auto spawn_groups() noexcept -> LevelSpawnGroups& { return spawn_groups_; }
    auto spawn_groups() const noexcept -> LevelSpawnGroups const& { return spawn_groups_; }
    auto fighter_spawns() noexcept -> FighterSpawnQueue& { return fighter_spawns_; }
    auto fighter_spawns() const noexcept -> FighterSpawnQueue const& { return fighter_spawns_; }
    auto capital_spawns() noexcept -> LevelCapitalSpawnEvents& { return capital_spawns_; }
    auto capital_spawns() const noexcept -> LevelCapitalSpawnEvents const& {
        return capital_spawns_;
    }
    auto turret_spawns() noexcept -> LevelTurretSpawnEvents& { return turret_spawns_; }
    auto turret_spawns() const noexcept -> LevelTurretSpawnEvents const& { return turret_spawns_; }
    auto triggers() const noexcept -> std::span<EventTrigger const> { return triggers_; }
    auto trigger_events() const noexcept -> std::span<EventHandle const> { return trigger_events_; }
    auto spawn_event(EventHandle event) const noexcept -> IndexSpan {
        return spawn_events_[event.spawn()];
    }

    /* **************************************** */
    // Scheduling and dispatch
    /* **************************************** */
    void collect_ready(ConditionManager const& conditions);
    auto active_triggers() const noexcept -> std::span<TriggerIndex const> {
        return active_triggers_;
    }
    void enqueue(EventHandle event) noexcept;
    void dispatch_preparation(LevelSpawnManager& spawns, LevelSpawnContext const& context);
    auto dispatch_tick_end(Timers& timers,
                           SimClock const& clock,
                           LevelState& state,
                           TeamArray<TeamPoints>& points) -> std::optional<LevelResult>;

    auto pending_tick_end_events() const noexcept -> std::span<EventHandle const> {
        return std::span{tick_end_events_}.subspan(tick_end_read_cursor_);
    }

  private:
    auto consume_preparation_event() noexcept -> std::optional<EventHandle>;

    LevelSpawnGroups spawn_groups_;
    FighterSpawnQueue fighter_spawns_;
    LevelCapitalSpawnEvents capital_spawns_;
    LevelTurretSpawnEvents turret_spawns_;
    VirtualArray<IndexSpan> spawn_events_;
    VirtualArray<StartTimerEvent> start_timer_events_;
    ChangePointsEvents change_points_events_;

    VirtualArray<EventTrigger> triggers_;
    VirtualArray<EventHandle> trigger_events_;
    VirtualArray<TriggerIndex> active_triggers_;

    VirtualArray<EventHandle> preparation_events_;
    std::uint32_t preparation_read_cursor_{};
    VirtualArray<EventHandle> tick_end_events_;
    std::uint32_t tick_end_read_cursor_{};
};
}
