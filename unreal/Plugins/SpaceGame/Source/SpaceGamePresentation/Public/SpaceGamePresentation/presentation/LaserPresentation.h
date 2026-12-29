#pragma once

#include <ioj/presentation/level_frame.h>
#include <ioj/team_array.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>

#include <CoreMinimal.h>
#include <Math/Color.h>

namespace ioj {
class USandboxISMCComponent;
struct FLevelPresentation;
} // namespace ioj
class FSandboxISMCInstanceChunkWriter;

namespace ioj {
struct SPACEGAMEPRESENTATION_API FLaserPresentation {
    friend FLevelPresentation;
  public:
    static constexpr int32 n_custom_ismc_floats{5};

    FLaserPresentation(USandboxISMCComponent& component,
                       TeamArray<FLinearColor> const& team_colours);

    void set_actor_config(FLaserProjectileConfig const* new_config) noexcept {
        actor_config = new_config;
    }
  private:
    void clear_runtime_state_presentation();
    void begin_play_presentation(presentation::LaserView const& lasers, int32 reserve);
    void end_tick_presentation();

    void configure_ismc();
    void fill_chunk(presentation::LaserView const& lasers,
                    FSandboxISMCInstanceChunkWriter& chunk) const;
    void update_ismc(presentation::LaserView const& lasers);

    FLaserProjectileConfig const* actor_config{nullptr};

    USandboxISMCComponent* instances{nullptr};
    TeamArray<FLinearColor> const& team_colours_;

    auto source_colour(sim::LaserSource source) const -> FLinearColor;
};

} // namespace ioj
