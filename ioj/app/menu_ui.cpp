#include "app/menu_ui.h"

#include "app/application_queue.h"
#include "app/application_work.h"
#include "app/input/physical/physical_input_batch.h"
#include <ioj/input/logical/actions.h>
#include <ioj/input/physical/button_state.h>
#include <ioj/input/physical/event_kind.h>
#include <ioj/input/physical/physical_key.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/vector.h>

#include <imgui.h>

#include <algorithm>
#include <chrono>

namespace ioj {
namespace {
void process_imgui_input(ImGuiIO& io, PhysicalInputBatch const& events, float pixel_density) {
    auto const buttons{events.pointer_buttons.view()};
    auto const motions{events.motions.view()};
    auto const wheels{events.wheels.view()};
    auto const move_mouse = [&](Vector2f position) {
        io.AddMousePosEvent(position.x() * pixel_density, position.y() * pixel_density);
    };

    for (auto const [kind, row] : events.order) {
        switch (kind) {
            case PhysicalEventKind::PointerMotion:
                move_mouse(motions.positions()[row]);
                break;
            case PhysicalEventKind::PointerButton:
                if (buttons.keys()[row] == PhysicalKey::LeftMouseButton) {
                    move_mouse(buttons.positions()[row]);
                    io.AddMouseButtonEvent(ImGuiMouseButton_Left,
                                           buttons.states()[row] == ButtonState::Pressed);
                }
                break;
            case PhysicalEventKind::Wheel:
                move_mouse(wheels.positions()[row]);
                io.AddMouseWheelEvent(0.f, wheels.steps()[row]);
                break;
            case PhysicalEventKind::FocusGained:
            case PhysicalEventKind::FocusLost:
                io.AddFocusEvent(kind == PhysicalEventKind::FocusGained);
                break;
            default:
                break;
        }
    }
}

void main_menu_buttons(ApplicationQueue& work) {
    constexpr ImVec2 size{140.f, 0.f};
    auto const page_button = [&](char const* label, MainMenuItem page) {
        if (ImGui::Button(label, size)) {
            work.order.push_back(ApplicationWork::make_navigate(MenuDestination::make_page(page)));
        }
    };

    page_button("Select Level", MainMenuItem::SelectLevel);
    page_button("Data Archive", MainMenuItem::DataArchive);
    page_button("Video", MainMenuItem::Video);
    page_button("Gameplay", MainMenuItem::Gameplay);
    page_button("Audio", MainMenuItem::Audio);
    page_button("Controls", MainMenuItem::Controls);
    page_button("Accessibility", MainMenuItem::Accessibility);
    page_button("System", MainMenuItem::System);

    if (ImGui::Button("Quit", size)) {
        work.order.push_back(ApplicationWork::make_quit());
    }
}

void main_menu(ImVec2 display, ApplicationQueue& work) {
    constexpr auto flags{ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav};
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(display);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    if (ImGui::Begin("Main Menu", nullptr, flags)) {
        main_menu_buttons(work);
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void pause_menu(ImVec2 display) {
    constexpr auto flags{ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollbar};
    ImGui::SetNextWindowPos({display.x * 0.5f, display.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({std::min(display.x, 400.f), std::min(display.y, 240.f)});
    ImGui::Begin("Pause", nullptr, flags);
    ImGui::End();
}
}

void MenuUi::DestroyContext::operator()(ImGuiContext* context) const {
    ImGui::DestroyContext(context);
}

auto MenuUi::draw(MenuScreen screen,
                  ScreenResolution size,
                  PhysicalInputBatch const& events,
                  float pixel_density,
                  ApplicationQueue& work) -> ImDrawData* {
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

        io.Fonts->Build();
        io.Fonts->SetTexID(ImTextureID{1});
    }

    ImGui::SetCurrentContext(context_.get());
    auto& io{ImGui::GetIO()};
    io.DisplaySize = {static_cast<float>(size.width), static_cast<float>(size.height)};

    constexpr float minimum_frame_seconds{1e-6f};
    auto const now{std::chrono::steady_clock::now()};
    if (previous_frame_ != std::chrono::steady_clock::time_point{}) {
        auto const elapsed_seconds{std::chrono::duration<float>{now - previous_frame_}.count()};
        io.DeltaTime = std::max(minimum_frame_seconds, elapsed_seconds);
    }
    previous_frame_ = now;

    process_imgui_input(io, events, pixel_density);
    ImGui::NewFrame();

    if (screen == MenuScreen::Main) {
        main_menu(io.DisplaySize, work);
    } else {
        pause_menu(io.DisplaySize);
    }

    ImGui::Render();
    return ImGui::GetDrawData();
}
}
