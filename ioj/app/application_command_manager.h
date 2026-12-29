#pragma once

#include "app/application_command.h"
#include "app/launch_request.h"
#include <ioj/menu/menu_destination.h>
#include <ioj/virtual_array.h>

namespace ioj {
class MainMenu;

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

  private:
    VirtualArray<ApplicationCommand> commands_;
    VirtualArray<LaunchRequest> launches_;
};
}
