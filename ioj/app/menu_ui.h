#pragma once

#include <ioj/input/logical/actions.h>
#include <ioj/settings/screen_resolution.h>

#include <chrono>
#include <cstdint>
#include <memory>

struct ImDrawData;
struct ImGuiContext;

namespace ioj {
class ApplicationCommandManager;
enum class MenuScreen : std::uint8_t;
struct PhysicalInputBatch;

enum class MenuUiEvent : std::uint8_t { None, ButtonPressed };

struct MenuFrame {
    ImDrawData* draw_data{};
    MenuUiEvent event{MenuUiEvent::None};
};

class MenuUi {
  public:
    void reset_frame_time() { previous_frame_ = {}; }
    auto draw(MenuScreen screen,
              MainMenuItem page,
              ScreenResolution size,
              PhysicalInputBatch const& events,
              ApplicationCommandManager& commands) -> MenuFrame;

  private:
    struct DestroyContext {
        void operator()(ImGuiContext* context) const;
    };
    std::unique_ptr<ImGuiContext, DestroyContext> context_;
    std::chrono::steady_clock::time_point previous_frame_{};
};
}
