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

#include <memory_resource>
#include <optional>
#include <span>
#include <vector>

namespace ioj::sim {
class ConditionManager;
class LevelSpawnManager;
class Timers;
struct SimClock;
struct LevelSpawnContext;

class LevelEventManager {
  public:
    using TriggerIndex = std::uint32_t;

    explicit LevelEventManager(
        std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : spawn_events_{&memory}
        , start_timer_events_{&memory}
        , triggers_{&memory}
        , trigger_events_{&memory}
        , active_triggers_{&memory}
        , preparation_events_{&memory}
        , tick_end_events_{&memory} {}

    /* **************************************** */
    // Definitions
    /* **************************************** */
    void add_spawn_group(EntityType type, std::int32_t offset, std::int32_t count);
    auto add_spawn_event(IndexSpan groups) -> EventHandle;
    auto add_start_timer_event(StartTimerEvent event) -> EventHandle;
    auto add_change_points_event(levels::ChangePointsEffect effect) -> EventHandle;
    auto change_points_event(EventHandle event) const -> levels::ChangePointsEffect {
        auto const index{event.change_points()};
        return {.team = change_points_events_.teams()[index],
                .delta = change_points_events_.deltas()[index]};
    }

    void add_trigger(ExprHandle condition, std::span<EventHandle const> events);
    auto spawn_count() const -> std::uint32_t {
        return fighter_spawns_.size() + capital_spawns_.size() + turret_spawns_.size();
    }

    auto spawn_groups() -> LevelSpawnGroups& { return spawn_groups_; }
    auto spawn_groups() const -> LevelSpawnGroups const& { return spawn_groups_; }
    auto fighter_spawns() -> FighterSpawnQueue& { return fighter_spawns_; }
    auto fighter_spawns() const -> FighterSpawnQueue const& { return fighter_spawns_; }
    auto capital_spawns() -> LevelCapitalSpawnEvents& { return capital_spawns_; }
    auto capital_spawns() const -> LevelCapitalSpawnEvents const& { return capital_spawns_; }
    auto turret_spawns() -> LevelTurretSpawnEvents& { return turret_spawns_; }
    auto turret_spawns() const -> LevelTurretSpawnEvents const& { return turret_spawns_; }
    auto triggers() const -> std::span<EventTrigger const> { return triggers_; }
    auto trigger_events() const -> std::span<EventHandle const> { return trigger_events_; }
    auto spawn_event(EventHandle event) const -> IndexSpan { return spawn_events_[event.spawn()]; }

    /* **************************************** */
    // Scheduling and dispatch
    /* **************************************** */
    void collect_ready(ConditionManager const& conditions);
    auto active_triggers() const -> std::span<TriggerIndex const> { return active_triggers_; }
    void enqueue(EventHandle event);
    void dispatch_preparation(LevelSpawnManager& spawns, LevelSpawnContext const& context);
    auto dispatch_tick_end(Timers& timers,
                           SimClock const& clock,
                           LevelState& state,
                           TeamArray<TeamPoints>& points) -> std::optional<LevelResult>;

    auto pending_tick_end_events() const -> std::span<EventHandle const> {
        return std::span{tick_end_events_}.subspan(tick_end_read_cursor_);
    }

  private:
    auto consume_preparation_event() -> std::optional<EventHandle>;

    LevelSpawnGroups spawn_groups_;
    FighterSpawnQueue fighter_spawns_;
    LevelCapitalSpawnEvents capital_spawns_;
    LevelTurretSpawnEvents turret_spawns_;
    std::pmr::vector<IndexSpan> spawn_events_;
    std::pmr::vector<StartTimerEvent> start_timer_events_;
    ChangePointsEvents change_points_events_;

    std::pmr::vector<EventTrigger> triggers_;
    std::pmr::vector<EventHandle> trigger_events_;
    std::pmr::vector<TriggerIndex> active_triggers_;

    std::pmr::vector<EventHandle> preparation_events_;
    std::size_t preparation_read_cursor_{};
    std::pmr::vector<EventHandle> tick_end_events_;
    std::size_t tick_end_read_cursor_{};
};
}
