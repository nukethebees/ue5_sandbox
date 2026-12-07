#pragma once

#include <ioj/enum_array.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/ordnance/missile_launch.h>
#include <ioj/sim/tasks/capital_cohesion.h>
#include <ioj/sim/tasks/fighter_squads.h>
#include <ioj/sim/tasks/influence_grid.h>
#include <ioj/sim/tasks/instruction.h>
#include <ioj/sim/tasks/instruction_handle.h>
#include <ioj/sim/tasks/task_id.h>
#include <ioj/team_array.h>

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory_resource>
#include <optional>
#include <span>
#include <vector>

namespace ioj::sim::tasks {
struct TaskAllocationContext;
using AttackRegion = std::array<std::int64_t, 3>;

struct EconomicStats {
    float points_per_minute{};
    std::uint32_t working_routes{};
    std::uint32_t guard_squads{};
};

struct KillObjectiveId {
    bool operator==(KillObjectiveId const&) const = default;

    EntityId entity{};
    std::size_t squad{std::dynamic_extent};
};

struct EconomicGuardAssignment {
    std::size_t cell{std::dynamic_extent};
    EntityId hauler{};
};

// Store task programs. Allocate them to entities.
class TaskManager {
  public:
    using AllocationCountdown = std::uint32_t;
    using TaskValue = std::int64_t;

    static constexpr InstructionHandle idle_instruction{0};
    static constexpr Instruction jump_to_idle{Instruction::make_jump(idle_instruction)};
    static constexpr AllocationCountdown allocation_period_ticks{60};
    static constexpr AllocationCountdown initial_allocation_countdown{1};

    /* **************************************** */
    // Lifecycle
    /* **************************************** */
    // Keep the resource alive until after this manager and its storage are destroyed.
    explicit TaskManager(std::pmr::memory_resource& resource = *std::pmr::new_delete_resource());
    void initialise_influence_grid(settings::InfluenceGrid const& config) {
        influence_grid_.initialise(config);
    }
    void configure_aggression(double half_life_seconds, double half_saturation);

    /* **************************************** */
    // Task registration
    /* **************************************** */
    // Task instructions must end with jump_to_idle. Registration is independent of team activation.
    [[nodiscard]] auto add_task(std::span<Instruction const> instructions) -> TaskId;
    [[nodiscard]] auto add_task(std::initializer_list<Instruction> instructions) -> TaskId;

    /* **************************************** */
    // Accessors
    /* **************************************** */
    [[nodiscard]] auto instruction(InstructionHandle const handle) const -> Instruction {
        assert(handle.index() < instructions_.size());
        return instructions_[handle.index()];
    }
    [[nodiscard]] auto first_instruction(TaskId const task) const -> InstructionHandle {
        assert(task.index() < task_entries_.size());
        return task_entries_[task.index()];
    }
    [[nodiscard]] auto task_value(TaskId const task) const -> TaskValue {
        assert(task.index() < task_values_.size());
        return task_values_[task.index()];
    }
    [[nodiscard]] auto player_kill_values() const -> TeamArray<TaskValue> const& {
        return player_kill_values_;
    }
    [[nodiscard]] auto missile_orders() const -> std::span<ordnance::MissileOrder const> {
        return missile_orders_;
    }
    [[nodiscard]] auto influence_grid() const -> InfluenceGrid const& { return influence_grid_; }
    [[nodiscard]] auto economic_stats() const -> TeamArray<EconomicStats> const& {
        return economic_stats_;
    }
    [[nodiscard]] auto power_node_attack_bonus(EntityId node) const -> std::uint32_t {
        assert(node.entity_type() == EntityType::PowerNode);
        return node.index() < power_node_attack_bonuses_.size()
                 ? power_node_attack_bonuses_[node.index()]
                 : 0;
    }
    // Indexed by the team that suffered the losses, then the team responsible.
    [[nodiscard]] auto aggression() const -> TeamArray<TeamArray<std::uint32_t>> const& {
        return aggression_;
    }
    [[nodiscard]] auto capital_cohesion() const -> CapitalCohesion const& {
        return capital_cohesion_;
    }

    /* **************************************** */
    // Planning and allocation
    /* **************************************** */
    // Call once per simulation tick
    void allocate(TaskAllocationContext ctx);

  private:
    struct DefenceTask {
        std::size_t cell;
        TaskId id;
    };

    struct SquadFlank {
        TaskId program{};
        EntityId target{};
    };

    auto defence_task(Team team, std::size_t cell) -> TaskId;
    auto attack_task(SquadFlank& flank,
                     FighterSquad const& squad,
                     EntityId target,
                     Vector3d target_position,
                     TaskId direct_task) -> TaskId;
    auto update_aggression(TaskAllocationContext ctx) -> EnumArray<double, Team, Team>;

    std::pmr::vector<Instruction> instructions_;

    std::pmr::vector<InstructionHandle> task_entries_;
    std::pmr::vector<TaskValue> task_values_;
    TeamArray<TaskValue> player_kill_values_{};
    TeamArray<EconomicStats> economic_stats_{};
    std::pmr::vector<std::uint32_t> power_node_attack_bonuses_;

    double aggression_half_life_seconds_{60.};
    double aggression_half_saturation_{800.};
    double previous_aggression_time_{};
    std::size_t accounted_kills_{};
    EnumArray<double, Team, Team> previous_damage_totals_{};
    EnumArray<double, Team, Team> aggression_scores_{};
    TeamArray<TeamArray<std::uint32_t>> aggression_{};

    AllocationCountdown allocation_countdown_{initial_allocation_countdown};
    TeamArray<std::pmr::vector<TaskId>> active_tasks_;
    FighterSquads squads_;
    InfluenceGrid influence_grid_;
    CapitalCohesion capital_cohesion_;
    std::pmr::vector<KillObjectiveId> squad_orders_;
    std::pmr::vector<std::optional<AttackRegion>> squad_regions_;
    std::pmr::vector<SquadFlank> squad_flanks_;
    std::pmr::vector<EconomicGuardAssignment> economic_guards_;
    std::pmr::vector<std::size_t> squad_defence_cells_;
    TeamArray<std::pmr::vector<DefenceTask>> defence_tasks_;
    std::pmr::vector<TaskId> capital_repair_tasks_;
    std::pmr::vector<ordnance::MissileOrder> missile_orders_;
};
}
