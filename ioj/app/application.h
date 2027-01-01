#pragma once

#include "app/window.h"
#include <ioj/gpu_device.h>
#include <ioj/gpu_instance.h>
#include <ioj/input/input_system.h>
#include <ioj/input/physical/physical_input_system.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/level_definition.h>
#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/renderer.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_sim.h>

namespace ioj {
struct CliArgs;

class Application {
  public:
    Application(Window window, PlayerSettings settings);
    void run(CliArgs const& args, levels::LevelDefinition const& definition);

  private:
    auto process_input(double seconds,
                       sim::LevelSim& simulation,
                       presentation::LevelPresentationSystems& presentation,
                       levels::ControlContext context) -> bool;

    Window window_;
    PlayerSettings settings_;
    GpuInstance gpu_instance_;
    [[maybe_unused]] Renderer renderer_;
    [[maybe_unused]] GpuDevice gpu_device_;
    PhysicalInputSystem devices_;
    InputSystem input_;
};
}
