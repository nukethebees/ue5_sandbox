#include <ioj/presentation/level_presentation_systems.h>

#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/levels/presentation_mode.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/level_init.h>

namespace ioj::presentation {
void LevelPresentationSystems::initialize(levels::LevelDefinition const& definition,
                                          levels::LaunchOptions const& options,
                                          double const tick_period,
                                          float const observer_speed,
                                          LevelInit& init,
                                          LevelFrame& frame) {
    if (options.presentation_mode == levels::PresentationMode::SimulationOnly) {
        return;
    }

    mode_ = Mode::Visual;
    auto const& settings{definition.settings()};
    explosions_.initialize(settings.presentation, tick_period);
    init.explosion_configurations = explosions_.configurations();
    initialize_sparks(settings.presentation);
    initialize_hud(settings.hud, frame);

    if (options.observer_camera || definition.camera()) {
        initialize_camera(definition, options, observer_speed);
        mode_ = Mode::VisualWithCamera;
        frame.camera = &observer_camera_;
    }
}

void LevelPresentationSystems::update(sim::SimTick const completed_ticks,
                                      double const seconds,
                                      LevelFrame& frame) {
    if (mode_ == Mode::SimulationOnly) {
        return;
    }

    frame.explosions = explosions_.update(completed_ticks, frame.events);
    frame.sparks = update_sparks(static_cast<float>(seconds), frame.events);
    update_hud(seconds, frame);
    if (mode_ == Mode::VisualWithCamera) {
        frame.camera = &observer_camera_;
    }
}

void LevelPresentationSystems::advance_camera(ObserverInput const& input, double const seconds) {
    if (mode_ == Mode::VisualWithCamera) {
        observer_camera_.advance(input, seconds);
    }
}
}
