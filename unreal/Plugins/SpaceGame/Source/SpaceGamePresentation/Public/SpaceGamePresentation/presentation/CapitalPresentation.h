#pragma once
#include <ioj/presentation/level_frame.h>
#include <SpaceGamePresentation/entities/TeamColours.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>
#include <SpaceGamePresentation/support/DrawDebugConfig.h>

#include <SandboxShaders/ExplosionEffect/ExplosionEffectRendererComponent.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <CoreMinimal.h>

class UInstancedStaticMeshComponent;
class UExplosionEffectRendererComponent;

namespace ioj {
struct FLevelPresentation;
} // namespace ioj

namespace ioj {
struct SPACEGAMEPRESENTATION_API FCapitalPresentation {
    friend struct FLevelPresentation;
  public:
    static constexpr bool is_world_space{false};
    static constexpr int32 n_custom_ismc_floats{3};

    FCapitalPresentation(UInstancedStaticMeshComponent& component,
                         UInstancedStaticMeshComponent& dying_hulls,
                         UExplosionEffectRendererComponent& explosions,
                         FTeamColours const& team_colours);

    void set_actor_config(FCapitalShipConfig const* new_config,
                          settings::CapitalPresentation const& settings) noexcept;
  private:
    void clear_runtime_state_presentation();
    void begin_play_presentation(presentation::AgentDisplayBatch const& entities,
                                 presentation::rotators3f::ConstView rotations);
    void update_visual_data(presentation::InstanceChanges const& changes);
    void start_death_sequence(int32 live_index);
    void advance_death_clock(float dt);
    void publish_due_explosions();

    void configure_ismc();
    void add_initial_visual_instances(presentation::AgentDisplayBatch const& entities,
                                      presentation::rotators3f::ConstView rotations);
    void validate_array_sizes(int32 count) const;

    struct FPendingExplosion {
        bool operator<(FPendingExplosion const& other) const { return due < other.due; }

        double due;
        FExplosionEffectSpawn spawn;
        FPrimitiveInstanceId hull{};
    };

    FCapitalShipConfig const* actor_config{nullptr};
    settings::CapitalPresentation const* settings_{};
    UInstancedStaticMeshComponent* instances{nullptr};
    UInstancedStaticMeshComponent& dying_hulls_;
    UExplosionEffectRendererComponent& explosions_;
    FTeamColours const& team_colours_;
    double death_clock_{};
    TArray<FPendingExplosion> pending_explosions_;
    TArray<FExplosionEffectSpawn> due_explosions_;
};

} // namespace ioj
