#pragma once

#include "app/application_command_manager.h"
#include "app/application_error.h"
#include "app/window.h"
#include <ioj/gpu_device.h>
#include <ioj/gpu_instance.h>
#include <ioj/input/input_system.h>
#include <ioj/input/physical/physical_input_system.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/level_definition.h>
#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/renderer.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_sim.h>

#include <expected>
#include <optional>
#include <utility>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif

namespace ioj {
class ApplicationErrors;
struct CliArgs;
class GamePaths;

struct Presentation {
    Window window;
    PlayerSettings settings;
    GpuInstance gpu_instance;
    Renderer renderer;
    GpuDevice gpu_device;
    PhysicalInputSystem devices{*window.sdl_window()};
    InputSystem input{settings.application().observer};
    presentation::LevelPresentationSystems systems;

    auto process_input(double seconds,
                       sim::LevelSim& simulation,
                       levels::ControlContext context) noexcept -> bool;
};

class Application {
  public:
    Application() = default;
    Application(Window&& window, PlayerSettings&& settings)
        : presentation_{std::in_place, std::move(window), std::move(settings)} {}

    static auto create(CliArgs const& args,
                       GamePaths const& paths,
                       s7::S7Sources& sources,
                       ApplicationErrors& errors) noexcept
        -> std::expected<Application, ErrorHandle>;

    void run(CliArgs const& args, levels::LevelDefinition const& definition) noexcept;
  private:
    void run_level(CliArgs const& args, levels::LevelDefinition const& definition) noexcept;
    auto dispatch_commands() noexcept -> DispatchResult;

    std::optional<Presentation> presentation_;
    ApplicationCommandManager commands_;
};
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
