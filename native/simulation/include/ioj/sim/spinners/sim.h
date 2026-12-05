#pragma once
#include <ioj/column_math.h>
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/spinners/phase_inputs.h>
#include <ioj/sim/spinners/spinner_entity_data.h>
#include <ioj/sim/spinners/spinner_sim_config.h>
#include <ioj/vectors3f.h>

#include <cassert>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class LevelSpawnManager;
struct SpawnContext;
struct SimClock;
}

namespace ioj::sim::spinners {
class InitialisationInterface;
class PreparationInterface;
class ThinkingInterface;
class ActionInterface;
class SpawnInterface;

// Simulate rotating emitters. Schedule laser bursts.
struct Sim {
    using EntityStorage = SpinnerEntityData;

    explicit Sim(EntityTables& tables,
                 std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : tables_{tables}
        , entities_{memory} {}
    Sim(Sim const&) = delete;
    Sim(Sim&&) = delete;
    auto operator=(Sim const&) -> Sim& = delete;
    auto operator=(Sim&&) -> Sim& = delete;

    /* **************************************** */
    // Configuration
    /* **************************************** */
    auto get_entities() const -> EntityStorage::CompactConstView { return entities_.const_view(); }

    /* **************************************** */
    // Accessors
    /* **************************************** */
    auto num_instances() const noexcept -> std::uint32_t;

  private:
    /* **************************************** */
    // Sim phases
    /* **************************************** */
    void initialise(SpinnerSimConfig const& new_config, SimClock const& clock);
    void update_entity_lookup_table(EntityTables& tables, SimClock const& clock);
    void prepare_tick(float dt, EntityTables& tables, SimClock const& clock);
    void think(float dt);
    void apply_movement(ActionInputs const inputs);
    void generate_fire_commands(ThinkingInputs const inputs);
    void materialize_fire_commands(ActionInputs const inputs, Quaternion4d delta);

    /* **************************************** */
    // Spawning
    /* **************************************** */
    auto spawn_instances(vectors3f::ConstView const new_locations,
                         std::span<float const> const new_yaws,
                         std::span<NonNegative<std::int32_t> const> const new_fire_point_indices,
                         SpawnContext context) -> std::span<EntityId const>;

    /* **************************************** */
    // Firing
    /* **************************************** */
    void fire_lasers(ThinkingInputs const inputs);

    friend class InitialisationInterface;
    friend class PreparationInterface;
    friend class ThinkingInterface;
    friend class ActionInterface;
    friend class SpawnInterface;
    friend struct SpinnerSpawnTestAccess;

    float planned_yaw_delta_{};
    SpinnerSimConfig config_{};
    NonNegative<std::int16_t> cooldown_restart_ticks_{};
    std::int16_t cooldown_cleaner_{};

    EntityTables& tables_;
    EntityStorage entities_{};
};
} // namespace ioj::sim::spinners
