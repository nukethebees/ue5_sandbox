#pragma once

#include <ioj/presentation/level_frame.h>
#include <ioj/settings/spark_settings.h>
#include <SpaceGamePresentation/entities/TeamColours.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>

#include <CoreMinimal.h>

namespace ioj {
class USandboxISMCComponent;
struct FLevelPresentation;
} // namespace ioj
class FSandboxISMCInstanceChunkWriter;
class FSparkEffects;

namespace ioj {
struct SPACEGAMEPRESENTATION_API FLaserPresentation {
    friend struct FLevelPresentation;
  public:
    static constexpr int32 n_custom_ismc_floats{5};

    FLaserPresentation(USandboxISMCComponent& component, FTeamColours const& team_colours);

    auto get_config() const noexcept -> FLaserProjectileConfig const* { return actor_config; }
    void set_actor_config(FLaserProjectileConfig const* new_config) noexcept {
        actor_config = new_config;
    }
    void set_spark_effects(FSparkEffects& effects) noexcept { spark_effects_ = &effects; }
  private:
    void clear_runtime_state_presentation();
    void begin_play_presentation(presentation::LaserView const& lasers, int32 reserve);
    void end_tick_presentation();

    void configure_ismc();
    void fill_chunk(presentation::LaserView const& lasers,
                    FSandboxISMCInstanceChunkWriter& chunk) const;
    void update_ismc(presentation::LaserView const& lasers);
    void queue_hit_sparks(presentation::laser_hit_details::ConstView impacts,
                          sim::SimTick tick,
                          std::span<sim::FrameEventCounts const> ticks,
                          presentation::SparkBurstStyle const& style);

    FLaserProjectileConfig const* actor_config{nullptr};

    USandboxISMCComponent* instances{nullptr};
    FTeamColours const& team_colours_;

    FSparkEffects* spark_effects_{nullptr};

    auto source_colour(sim::LaserSource source) const -> FLinearColor;
};

} // namespace ioj
