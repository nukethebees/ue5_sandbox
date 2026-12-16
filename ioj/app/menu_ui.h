#pragma once

#include <ioj/host/menu_frame.h>
#include <ioj/menu/player_menu.h>
#include <ioj/settings/screen_resolution.h>

#include <chrono>
#include <memory>
#include <vector>

struct ImGuiContext;

namespace ioj {
class MenuUi {
  public:
    auto draw(MenuScreen screen, ScreenResolution size) -> host::MenuFrame;

  private:
    struct DestroyContext {
        void operator()(ImGuiContext* context) const;
    };
    std::unique_ptr<ImGuiContext, DestroyContext> context_;
    std::vector<host::MenuTriangle> triangles_;
    std::chrono::steady_clock::time_point previous_frame_{};
};
}
