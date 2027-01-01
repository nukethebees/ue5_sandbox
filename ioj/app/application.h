#pragma once

#include "app/application_command_manager.h"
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

#include <optional>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif

namespace ioj {
struct CliArgs;

struct Presentation {
    Window window;
    PlayerSettings settings;
    GpuInstance gpu_instance;
    Renderer renderer;
    GpuDevice gpu_device;
    PhysicalInputSystem devices{*window.sdl_window()};
    InputSystem input{settings.application().observer};
    presentation::LevelPresentationSystems systems;

    auto process_input(double seconds, sim::LevelSim& simulation, levels::ControlContext context)
        -> bool;
};

class Application {
  public:
    explicit Application(std::optional<Presentation>&& pres)
        : presentation_{std::move(pres)} {};

    void run(CliArgs const& args, levels::LevelDefinition const& definition);
  private:
    std::optional<Presentation> presentation_;
    ApplicationCommandManager commands_;
};
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
