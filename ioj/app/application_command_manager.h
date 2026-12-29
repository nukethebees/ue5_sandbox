#pragma once

#include "app/application_command.h"
#include "app/launch_request.h"
#include "app/run_mode.h"
#include <ioj/menu/menu_destination.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <expected>
#include <string_view>

namespace ioj {
struct ActiveLevel;
class ApplicationErrors;
class MainMenu;
class PlayerSettings;

enum class DispatchResult : std::uint8_t { Continue, Leave, Launch };
enum class DispatchContext : std::uint8_t { Menu, Editor, Game, Benchmark, Outside };

class ApplicationCommandManager {
  public:
    auto empty() const noexcept -> bool;
    void launch(LaunchRequest request);
    void return_to_main_menu();
    void quit();
    void ready();
    void recover_to_main_menu(ErrorHandle error);
    void navigate(MenuDestination destination);
    void close_settings_prompt(MainMenu& menu, SettingsPromptResult result);

    auto dispatch_menu(MainMenu& menu,
                       PlayerSettings const& settings,
                       ApplicationErrors& errors,
                       RunMode mode) -> std::expected<DispatchResult, ErrorHandle>;
    auto dispatch_editor(MainMenu& menu,
                         PlayerSettings const& settings,
                         ApplicationErrors& errors,
                         RunMode mode) -> std::expected<DispatchResult, ErrorHandle>;
    auto dispatch_game(MainMenu& menu,
                       PlayerSettings const& settings,
                       ApplicationErrors& errors,
                       RunMode mode,
                       ActiveLevel& level,
                       bool presenting,
                       std::string_view source_path) -> std::expected<DispatchResult, ErrorHandle>;
    auto dispatch_benchmark(MainMenu& menu,
                            PlayerSettings const& settings,
                            ApplicationErrors& errors,
                            ActiveLevel& level,
                            bool presenting) -> std::expected<DispatchResult, ErrorHandle>;
    // The output request is valid only on Launch.
    auto dispatch_after_leaving_child(MainMenu& menu,
                                      PlayerSettings const& settings,
                                      ApplicationErrors& errors,
                                      RunMode mode,
                                      LaunchRequest& request)
        -> std::expected<DispatchResult, ErrorHandle>;

  private:
    auto dispatch(DispatchContext context,
                  MainMenu& menu,
                  PlayerSettings const& settings,
                  ApplicationErrors& errors,
                  RunMode mode,
                  ActiveLevel* level,
                  bool presenting,
                  std::string_view source_path,
                  LaunchRequest* request) -> std::expected<DispatchResult, ErrorHandle>;
    void dispatch_navigation(MenuDestination destination,
                             MainMenu& menu,
                             PlayerSettings const& settings,
                             ActiveLevel* level,
                             bool presenting);

    VirtualArray<ApplicationCommand> commands_;
    VirtualArray<LaunchRequest> launches_;
};
}
