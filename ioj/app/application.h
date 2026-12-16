#pragma once

#include "app/application_errors.h"
#include "app/application_queue.h"
#include "app/application_work.h"
#include "app/engine.h"
#include "app/input/input_system.h"
#include "app/launch_request.h"
#include "app/menu_ui.h"
#include "app/native_endpoint.h"
#include "app/run_mode.h"
#include "app/window.h"
#include <ioj/input/logical/actions.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/save_browser.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_result.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <memory_resource>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ioj {
namespace simulation_benchmark {
struct BenchmarkOptions;
}
struct ActiveLevel;
struct CliArgs;
class StartupTimings;
namespace sim {
struct LevelSim;
}

class Application {
  public:
    Application(ApplicationErrors& errors,
                std::pmr::memory_resource& memory,
                Window window,
                s7::S7Sources sources,
                PlayerSettings settings,
                profiles::ProfileManager profiles,
                std::filesystem::path scripts_directory,
                RunMode run_mode);
    Application(Application const&) = delete;
    Application(Application&&) = delete;
    auto operator=(Application const&) -> Application& = delete;
    auto operator=(Application&&) -> Application& = delete;
    auto run(std::wstring const& engine_command_line, CliArgs const& args, StartupTimings& timings)
        -> ApplicationResult;
  private:
    static constexpr std::chrono::minutes readiness_timeout{2};

    enum class PresentationPhase : std::uint8_t {
        Starting,
        AwaitingWorld,
        Initializing,
        Presenting,
        Released,
    };

    auto run_application_session(CliArgs const& args,
                                 host::UnrealMessages& incoming,
                                 StartupTimings& timings) -> ApplicationResult;
    auto start_presentation() -> ApplicationResult;
    auto run_main_menu(host::UnrealMessages& incoming,
                       std::chrono::steady_clock::time_point& previous_input) -> ApplicationResult;
    auto queue_direct_launch(CliArgs const& args) -> ApplicationResult;
    auto tick_presentation(host::UnrealMessages& incoming) -> ApplicationResult;
    auto run_level_session(LaunchRequest request,
                           simulation_benchmark::BenchmarkOptions const* benchmark,
                           memory::BumpResource& arena,
                           host::UnrealMessages& incoming,
                           std::size_t& next_work,
                           std::chrono::steady_clock::time_point& previous_input)
        -> ApplicationResult;
    auto run_level_turns(ActiveLevel& level,
                         s7::S7FileIndex source,
                         bool direct,
                         simulation_benchmark::BenchmarkOptions const* benchmark,
                         host::UnrealMessages& incoming,
                         std::size_t& next_work,
                         std::chrono::steady_clock::time_point& previous_input)
        -> ApplicationResult;
    auto run_benchmark_launch(LaunchRequest request,
                              CliArgs const& args,
                              std::size_t& run_index,
                              memory::BumpResource& arena,
                              host::UnrealMessages& incoming,
                              std::size_t& next_work,
                              std::chrono::steady_clock::time_point& previous_input)
        -> std::expected<bool, ErrorHandle>;
    auto run_rendered_benchmark(ActiveLevel& level,
                                simulation_benchmark::BenchmarkOptions const& benchmark,
                                host::UnrealMessages& incoming,
                                std::chrono::steady_clock::time_point& previous_input)
        -> ApplicationResult;
    void close_level(ActiveLevel& level, ApplicationResult& result);
    void prepare_level_frame(ActiveLevel& level, LevelIndex index, std::string_view source_path);
    auto consume_reply(host::UnrealMessages const& incoming, host::UnrealMessageHandle handle)
        -> ApplicationResult;
    auto consume_level_replies(host::UnrealMessages const& incoming, ActiveLevel& level)
        -> ApplicationResult;
    auto check_probe_transition(ApplicationWork item) -> ApplicationResult;
    void dispatch_menu_work(ApplicationWork item);
    void dispatch_level_menu_work(ApplicationWork item, ActiveLevel& level);
    auto finish_viewport(host::ViewportResult result) -> ApplicationResult;
    auto synchronize_resize() -> ApplicationResult;
    auto process_input(std::chrono::steady_clock::time_point& previous_input) -> ApplicationResult;
    auto process_input(std::chrono::steady_clock::time_point& previous_input, ActiveLevel& level)
        -> ApplicationResult;
    auto process_input(std::chrono::steady_clock::time_point& previous_input,
                       InputRoute route,
                       auto on_action,
                       auto on_routed_input) -> ApplicationResult;
    void dispatch_menu_command(MenuCommand navigation);
    auto menu_route() const -> InputRoute;
    auto level_route(ActiveLevel const& level) const -> InputRoute;
    void handle_action(host::PlayerAction action, ActiveLevel& level);
    void open_pause(ActiveLevel& level);
    void request_navigation(MenuDestination destination);
    void dispatch_navigation(MenuDestination destination);
    void open_menu_page(MainMenuItem page);
    void resume_from_pause(ActiveLevel& level);
    void apply_menu(MenuUpdate update);
    void apply_preferences();
    void revert_display(host::ViewportOperation operation);
    void finish_preferences(GameSettingCategory category, host::SettingsAppliedView reply);
    void show_error(ApplicationError reason, std::string message);
    void publish_catalog();
    void clear_levels();
    auto append_level(levels::LevelDefinition&& definition, s7::S7FileIndex source) -> LevelHandle;
    auto resolve_level(LevelHandle handle) const -> std::expected<LevelIndex, std::string>;
    auto level_definitions() const -> std::span<levels::LevelDefinition const> {
        return level_definitions_;
    }
    void publish_profiles();
    void profile_action(MenuControl action);
    void finish_level(sim::LevelSim& simulation,
                      sim::LevelResult const& result,
                      ApplicationResult& session_result);

    ApplicationErrors& errors_;
    std::pmr::memory_resource& memory_;
    ApplicationQueue work_;
    Window window_;
    s7::S7Sources sources_;
    PlayerSettings settings_;
    MainMenu menu_;
    MenuUi menu_ui_;
    profiles::ProfileManager profiles_;
    profiles::SaveGameBrowser profile_browser_;
    host::NativeEndpoint endpoint_;
    InputSystem input_;
    PresentationPhase phase_{PresentationPhase::Starting};
    std::chrono::steady_clock::time_point readiness_deadline_{};
    std::filesystem::path scripts_directory_;
    std::pmr::vector<levels::LevelDefinition> level_definitions_;
    std::pmr::vector<s7::S7FileIndex> level_sources_;
    std::uint16_t level_generation_{};
    RunMode run_mode_;
};
}
