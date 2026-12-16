#pragma once

#include <ioj/menu/player_menu.h>
#include <ioj/settings/screen_resolution.h>

#include <chrono>
#include <memory>

struct ImDrawData;
struct ImGuiContext;

namespace ioj {
class MenuUi {
  public:
    auto draw(MenuScreen screen, ScreenResolution size) -> ImDrawData*;

  private:
    struct DestroyContext {
        void operator()(ImGuiContext* context) const;
    };
    std::unique_ptr<ImGuiContext, DestroyContext> context_;
    std::chrono::steady_clock::time_point previous_frame_{};
};
}
