#pragma once

#include <ioj/presentation/explosion_effects.h>
#include <ioj/presentation/hud_model.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/observer_camera.h>
#include <ioj/presentation/spark_queue.h>
#include <ioj/team_array.h>

#include <cstdint>

namespace ioj::levels {
class LevelDefinition;
struct LaunchOptions;
}

namespace ioj::presentation {
enum class ObserverCameraState : std::uint8_t { Inactive, Active };

class LevelPresentationSystems {
  public:
    void initialize(levels::LevelDefinition const& definition,
                    levels::LaunchOptions const& options,
                    sim::SimClock const& clock,
                    float observer_speed,
                    LevelFrame const& frame);
    void update(sim::SimClock const& clock, double seconds, LevelFrame const& frame);
    void advance_camera(ObserverInput const& input, double seconds);

  private:
    void initialize_sparks(settings::Presentation const& styles);
    void update_sparks(float seconds, FrameEvents const& events);

    void initialize_camera(levels::LevelDefinition const& definition,
                           levels::LaunchOptions const& options,
                           float speed);

    ExplosionEffects explosions_;
    ObserverCameraState camera_state_{ObserverCameraState::Inactive};
    ObserverCamera observer_camera_;
    SparkQueue sparks_{0};
    SparkBurstStyle spark_style_{};
    TeamArray<Vector3f> spark_colours_{};
    HudModel hud_;
};
}
