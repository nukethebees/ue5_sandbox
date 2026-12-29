#pragma once

#include <ioj/menu/main_menu.h>
#include <ioj/settings/screen_resolution.h>

#include <chrono>
#include <cstdint>
#include <memory>

struct ImDrawData;
struct ImGuiContext;

namespace ioj {
class ApplicationCommandManager;
struct PhysicalInputBatch;

enum class MenuUiEvent : std::uint8_t { None, ButtonPressed };

struct MenuFrame {
    ImDrawData* draw_data{};
    MenuUiEvent event{MenuUiEvent::None};
};

class MenuUi {
  public:
    void reset_frame_time() { previous_frame_ = {}; }
    auto draw(MainMenu const& menu,
              ScreenResolution size,
              PhysicalInputBatch const& events,
              float pixel_density,
              ApplicationCommandManager& commands) -> MenuFrame;

  private:
    struct DestroyContext {
        void operator()(ImGuiContext* context) const;
    };
    std::unique_ptr<ImGuiContext, DestroyContext> context_;
    std::chrono::steady_clock::time_point previous_frame_{};
};
}
