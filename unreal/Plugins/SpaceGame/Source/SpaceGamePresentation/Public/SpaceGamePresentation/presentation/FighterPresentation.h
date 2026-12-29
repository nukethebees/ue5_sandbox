#pragma once

#include <ioj/presentation/agent_display_batch.h>
#include <ioj/team_array.h>
#include <ioj/vector_views.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>
#include <SpaceGamePresentation/support/DrawDebugConfig.h>

#include <CoreMinimal.h>
#include <Math/Color.h>

namespace ioj {
class USandboxISMCComponent;
struct FLevelPresentation;
} // namespace ioj

namespace ioj {
struct SPACEGAMEPRESENTATION_API FFighterPresentation {
    friend FLevelPresentation;
  public:
    static constexpr int32 n_custom_ismc_floats{3};

    FFighterPresentation(USandboxISMCComponent& component,
                         TeamArray<FLinearColor> const& team_colours);

    void set_actor_config(FFighterConfig const* new_config) noexcept;
  private:
    void clear_runtime_state_presentation();
    void begin_play_presentation(presentation::AgentDisplayBatch const& entities,
                                 Vec3fView<true> aim_directions);
    void update_visual_data(presentation::AgentDisplayBatch const& entities,
                            Vec3fView<true> aim_directions);

    void configure_ismc();
    void update_ismc(presentation::AgentDisplayBatch const& entities,
                     Vec3fView<true> aim_directions);
    void draw_debug_locations(Vec3fView<true> locations);

    USandboxISMCComponent* instances{nullptr};
    TeamArray<FLinearColor> const& team_colours_;

    FFighterConfig const* actor_config{nullptr};
    TArray<int32> visible_indices_;

    FDrawDebugConfig debug_drawer;
    bool enable_ship_location_debug_drawing{false};
};

} // namespace ioj
