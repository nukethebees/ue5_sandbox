#pragma once

#include <ioj/presentation/explosions.h>
#include <ioj/presentation/hud_model.h>
#include <ioj/presentation/observer_camera.h>
#include <ioj/presentation/spark_queue.h>
#include <ioj/sim/sim_tick.h>
#include <ioj/team_array.h>

#include <cstdint>
#include <memory_resource>

namespace ioj::levels {
class LevelDefinition;
struct LaunchOptions;
}

namespace ioj::presentation {
struct LevelInit;

class LevelPresentationSystems {
  public:
    explicit LevelPresentationSystems(std::pmr::memory_resource& memory)
        : explosions_{memory}
        , sparks_{0, 0.f, memory} {}

    void initialize(levels::LevelDefinition const& definition,
                    levels::LaunchOptions const& options,
                    double tick_period,
                    float observer_speed,
                    LevelInit& init,
                    LevelFrame& frame);
    void update(sim::SimTick completed_ticks, double seconds, LevelFrame& frame);
    void advance_camera(ObserverInput const& input, double seconds);

  private:
    enum class Mode : std::uint8_t { SimulationOnly, Visual, VisualWithCamera };

    void initialize_sparks(settings::Presentation const& styles);
    auto update_sparks(float seconds, FrameEvents const& events) -> SparkFrameView;
    void initialize_hud(sim::HudSettings settings, LevelFrame& frame);
    void update_hud(double seconds, LevelFrame& frame);

    void initialize_camera(levels::LevelDefinition const& definition,
                           levels::LaunchOptions const& options,
                           float speed);

    Mode mode_{Mode::SimulationOnly};
    ExplosionEffects explosions_;
    ObserverCamera observer_camera_;
    SparkQueue sparks_;
    SparkBurstStyle spark_style_{};
    TeamArray<Vector3f> spark_colours_{};
    HudModel hud_;
};
}
