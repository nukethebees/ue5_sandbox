#pragma once
#include <ioj/presentation/level_frame.h>
#include <ioj/team_array.h>
#include <ioj/vector_views.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>
#include <SpaceGamePresentation/support/DrawDebugConfig.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <CoreMinimal.h>
#include <Math/Color.h>

class UInstancedStaticMeshComponent;

namespace ioj {
struct FLevelPresentation;
} // namespace ioj

namespace ioj {
struct SPACEGAMEPRESENTATION_API FCapitalPresentation {
    friend FLevelPresentation;
  public:
    static constexpr bool is_world_space{false};
    static constexpr int32 n_custom_ismc_floats{3};

    FCapitalPresentation(UInstancedStaticMeshComponent& component,
                         TeamArray<FLinearColor> const& team_colours);

    void set_actor_config(FCapitalShipConfig const* new_config) noexcept;
  private:
    void clear_runtime_state_presentation();
    void begin_play_presentation(presentation::AgentDisplayBatch const& entities,
                                 Quat4fView<true> rotations);
    void update_visual_data(presentation::InstanceChanges const& changes);

    void configure_ismc();
    void add_initial_visual_instances(presentation::AgentDisplayBatch const& entities,
                                      Quat4fView<true> rotations);
    void validate_array_sizes(int32 count) const;

    FCapitalShipConfig const* actor_config{nullptr};
    TMap<uint32, FPrimitiveInstanceId> instance_ids_;
    UInstancedStaticMeshComponent* instances{nullptr};
    TeamArray<FLinearColor> const& team_colours_;
};

} // namespace ioj
