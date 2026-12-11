#pragma once
#include <ioj/presentation/level_frame.h>
#include <SpaceGamePresentation/entities/TeamColours.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <CoreMinimal.h>

class UEnergyBombRendererComponent;
class UInstancedStaticMeshComponent;

namespace ioj {
struct FLevelPresentation;
} // namespace ioj

namespace ioj {
struct SPACEGAMEPRESENTATION_API FCapitalPresentation {
    friend struct FLevelPresentation;
  public:
    static constexpr bool is_world_space{false};
    static constexpr int32 n_custom_ismc_floats{3};

    FCapitalPresentation(UInstancedStaticMeshComponent& live_hulls,
                         UInstancedStaticMeshComponent& dying_hulls,
                         UEnergyBombRendererComponent& bombs,
                         FTeamColours const& team_colours);

    void set_actor_config(FCapitalShipConfig const* new_config,
                          settings::CapitalPresentation const& settings) noexcept;
  private:
    struct FDeathSequence {
        FTransform hull_transform;
        float elapsed{};
        int32 small_bombs_spawned{};
    };

    void clear_runtime_state_presentation();
    void begin_play_presentation(presentation::AgentDisplayBatch const& entities,
                                 presentation::QuaternionColumns const& rotations);
    void update_visual_data(presentation::InstanceChanges const& changes);

    void configure_ismc();
    void add_initial_visual_instances(presentation::AgentDisplayBatch const& entities,
                                      presentation::QuaternionColumns const& rotations);
    void start_death_sequence(int32 live_index);
    void tick_death_sequences(float dt);
    void validate_array_sizes(int32 count) const;

    FCapitalShipConfig const* actor_config{nullptr};
    settings::CapitalPresentation const* settings_{nullptr};

    UInstancedStaticMeshComponent* instances{nullptr};
    UInstancedStaticMeshComponent& dying_hulls_;
    UEnergyBombRendererComponent& bombs_;
    FTeamColours const& team_colours_;
    TArray<FDeathSequence> death_sequences_;
    TArray<FVector3f> hull_burst_centres_;
};

} // namespace ioj
