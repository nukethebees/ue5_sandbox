#include "app/menu_ui.h"

#include "app/application_command.h"
#include "app/application_queue.h"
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
    auto const move_mouse = [&](Vector2f position) {
        io.AddMousePosEvent(position.x() * pixel_density, position.y() * pixel_density);
    };

    for (auto const [kind, row] : events.order) {
        switch (kind) {
            case PhysicalEventKind::PointerMotion:
                move_mouse(events.motions.positions()[row]);
                break;
            case PhysicalEventKind::PointerButton:
                if (events.pointer_buttons.keys()[row] == PhysicalKey::LeftMouseButton) {
                    move_mouse(events.pointer_buttons.positions()[row]);
                    io.AddMouseButtonEvent(ImGuiMouseButton_Left,
                                           events.pointer_buttons.states()[row] ==
                                               ButtonState::Pressed);
                }
                break;
            case PhysicalEventKind::Wheel:
                move_mouse(events.wheels.positions()[row]);
                io.AddMouseWheelEvent(0.f, events.wheels.steps()[row]);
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

auto draw_sidebar(MainMenuItem page, ApplicationQueue& work) -> MenuUiEvent {
    constexpr ImVec2 size{140.f, 0.f};
    auto event{MenuUiEvent::None};
    auto const button = [&](char const* label, MainMenuItem item) {
        auto const clicked{ImGui::Button(label, size)};
        if (ImGui::IsItemActivated()) {
            event = MenuUiEvent::ButtonPressed;
        }

        if (!clicked || (item == MainMenuItem::LevelEditor && page == item)) {
            return;
        }

        work.order.push_back(item == MainMenuItem::Quit ? ApplicationCommand::make_quit()
                                                        : ApplicationCommand::make_navigate(
                                                              MenuDestination::make_page(item)));
    };

    ImGui::BeginGroup();
    button("Select Level", MainMenuItem::SelectLevel);
    button("Level Editor", MainMenuItem::LevelEditor);
    button("Data Archive", MainMenuItem::DataArchive);
    button("Video", MainMenuItem::Video);
    button("Gameplay", MainMenuItem::Gameplay);
    button("Audio", MainMenuItem::Audio);
    button("Controls", MainMenuItem::Controls);
    button("Accessibility", MainMenuItem::Accessibility);
    button("System", MainMenuItem::System);
    button("Quit", MainMenuItem::Quit);
    ImGui::EndGroup();

    return event;
}

void draw_level_editor() {
    ImGui::TextUnformatted("Level Editor");
}

auto main_menu(ImVec2 display, MainMenuItem page, ApplicationQueue& work) -> MenuUiEvent {
    constexpr auto flags{ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav};
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(display);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    auto event{MenuUiEvent::None};
    if (ImGui::Begin("Main Menu", nullptr, flags)) {
        event = draw_sidebar(page, work);
        if (page == MainMenuItem::LevelEditor) {
            ImGui::SameLine();
            draw_level_editor();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
    return event;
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

auto MenuUi::draw(MainMenu const& menu,
                  ScreenResolution size,
                  PhysicalInputBatch const& events,
                  float pixel_density,
                  ApplicationQueue& work) -> MenuFrame {
    auto const screen{menu.screen()};
    if ((screen != MenuScreen::Main && screen != MenuScreen::Pause) || size.width <= 0 ||
        size.height <= 0) {
        previous_frame_ = {};
        return {};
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

    auto event{MenuUiEvent::None};
    if (screen == MenuScreen::Main) {
        event = main_menu(io.DisplaySize, menu.page(), work);
    } else {
        pause_menu(io.DisplaySize);
    }

    ImGui::Render();
    return {ImGui::GetDrawData(), event};
}
}
