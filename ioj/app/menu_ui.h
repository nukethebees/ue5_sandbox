#pragma once

#include "app/window.h"
#include <ioj/menu/main_menu.h>

#include <chrono>
#include <cstdint>
#include <memory>

struct ImDrawData;
struct ImGuiContext;

namespace ioj {
struct ActiveLevel;
struct ApplicationQueue;
struct FrameTimings;
struct PhysicalInputBatch;

enum class MenuUiEvent : std::uint8_t { None, ButtonPressed };

struct MenuFrame {
    ImDrawData* draw_data{};
    MenuUiEvent event{MenuUiEvent::None};
};

class MenuUi {
  public:
    MenuUi();

    auto draw(MenuScreen screen,
              WindowSize size,
              PhysicalInputBatch const& events,
              float pixel_density,
              ApplicationQueue& work,
              ActiveLevel const* level = nullptr,
              FrameTimings const* timings = nullptr) -> MenuFrame;

  private:
    struct DestroyContext {
        void operator()(ImGuiContext* context) const;
    };
    std::unique_ptr<ImGuiContext, DestroyContext> context_;
    std::chrono::steady_clock::time_point previous_frame_{};
};
}
