#include "app/menu_ui.h"

#include <imgui.h>

#include <algorithm>
#include <chrono>

namespace ioj {
namespace {
void empty_window(char const* title, ImVec2 size) {
    ImGui::SetNextWindowPos({size.x * 0.5f, size.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({std::min(size.x, 400.f), std::min(size.y, 240.f)});
    ImGui::Begin(title,
                 nullptr,
                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings);
    ImGui::End();
}

void main_menu(ImVec2 size) {
    empty_window("Main Menu", size);
}

void pause_menu(ImVec2 size) {
    empty_window("Pause", size);
}
}

void MenuUi::DestroyContext::operator()(ImGuiContext* context) const {
    ImGui::DestroyContext(context);
}

auto MenuUi::draw(MenuScreen screen, ScreenResolution size) -> ImDrawData* {
    if ((screen != MenuScreen::Main && screen != MenuScreen::Pause) || size.width <= 0 ||
        size.height <= 0) {
        previous_frame_ = {};
        return nullptr;
    }

    if (!context_) {
        IMGUI_CHECKVERSION();
        context_.reset(ImGui::CreateContext());
        ImGui::SetCurrentContext(context_.get());
        auto& io{ImGui::GetIO()};
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        ImGui::StyleColorsDark();
        ImGui::GetStyle().WindowMinSize = {1.f, 1.f};
        ImGui::GetStyle().DisplayWindowPadding = {0.f, 0.f};
    }
    ImGui::SetCurrentContext(context_.get());
    auto& io{ImGui::GetIO()};
    io.DisplaySize = {static_cast<float>(size.width), static_cast<float>(size.height)};
    auto const now{std::chrono::steady_clock::now()};
    io.DeltaTime =
        previous_frame_ == std::chrono::steady_clock::time_point{}
            ? 1.f / 60.f
            : std::max(0.000001f, std::chrono::duration<float>{now - previous_frame_}.count());
    previous_frame_ = now;

    io.Fonts->GetTexDataAsRGBA32(nullptr, nullptr, nullptr);
    io.Fonts->SetTexID(ImTextureID{1});

    ImGui::NewFrame();
    if (screen == MenuScreen::Main) {
        main_menu(io.DisplaySize);
    } else {
        pause_menu(io.DisplaySize);
    }
    ImGui::Render();
    return ImGui::GetDrawData();
}
}
