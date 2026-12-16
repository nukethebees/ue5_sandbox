#pragma once

#include <ioj/menu/player_menu.h>
#include <ioj/settings/screen_resolution.h>

#include <chrono>
#include <memory>

struct ImDrawData;
struct ImGuiContext;

namespace ioj {
struct ApplicationQueue;
struct PhysicalInputBatch;

class MenuUi {
  public:
    auto draw(MenuScreen screen,
              ScreenResolution size,
              PhysicalInputBatch const& events,
              float pixel_density,
              ApplicationQueue& work) -> ImDrawData*;

  private:
    struct DestroyContext {
        void operator()(ImGuiContext* context) const;
    };
    std::unique_ptr<ImGuiContext, DestroyContext> context_;
    std::chrono::steady_clock::time_point previous_frame_{};
};
}
