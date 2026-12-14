#pragma once
#include <ioj/frame_memory_resource.h>
#include <ioj/sim/lasers/laser_hit_details.h>
#include <ioj/sim/lasers/laser_instances.h>
#include <ioj/sim/lasers/laser_sim_config.h>
#include <ioj/sim/lasers/laser_spawn_requests.h>
#include <ioj/sim/lasers/phase_inputs.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
struct LevelSim;
}

namespace ioj::sim::lasers {
class InitialisationInterface;
class PreparationInterface;
class ActionInterface;
class ResolutionCommitInterface;

// Advance laser projectiles. Produce hit damage.
struct Sim {
    using LaserSpawnRequests = lasers::LaserSpawnRequests;
    using LaserInstances = lasers::LaserInstances;
    using SpawnRequestStorage = LaserSpawnRequests;
    using InstanceStorage = LaserInstances;

    /* **************************************** */
    // Construction and access
    /* **************************************** */
    explicit Sim(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : instances_{memory}
        , pending_spawns_{memory} {}
    Sim(Sim const&) = delete;
    Sim(Sim&&) = delete;
    auto operator=(Sim const&) -> Sim& = delete;
    auto operator=(Sim&&) -> Sim& = delete;

    auto instances() const -> InstanceStorage::CompactConstView { return instances_.const_view(); }
    auto num_instances() const noexcept -> std::uint32_t;
    auto get_number_spawned() const noexcept -> std::uint32_t { return number_spawned_; }

    /* **************************************** */
    // Spawning and configuration
    /* **************************************** */
    // Fill every appended column before another append or commit. Serialize appends and
    // discard the returned view and its spans before either operation can invalidate them.
    auto append_spawn_requests(std::uint32_t count) -> LaserSpawnRequests::CompactView;
  private:
    /* **************************************** */
    // Tick phases
    /* **************************************** */
    void initialise(LaserSimConfig const& new_config);
    void commit_spawns(PreparationInputs inputs);
    void cleanup_instances(ResolutionCommitInputs inputs);
    void simulate(ActionInputs inputs);
    void finish_action();

    /* **************************************** */
    // Spawn preparation
    /* **************************************** */
    void preallocate_instances();
    void process_pending_spawns(PreparationInputs inputs);

    /* **************************************** */
    // Movement and collision
    /* **************************************** */
    void expire_instances(float dt, std::pmr::vector<LaserIndex>& pending_removals);
    void handle_collisions(ActionInputs inputs);
    void remove_instances(std::span<LaserIndex const> indices);

    /* **************************************** */
    // Buffer cleanup
    /* **************************************** */
    void clear_spawn_buffers();

    friend InitialisationInterface, PreparationInterface, ActionInterface,
        ResolutionCommitInterface;

    LaserSimConfig config_{};
    InstanceStorage instances_;
    SpawnRequestStorage pending_spawns_;
    std::uint32_t number_spawned_{0};
};
} // namespace ioj::sim::lasers
