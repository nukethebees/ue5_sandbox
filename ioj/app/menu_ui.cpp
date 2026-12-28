#include "app/menu_ui.h"

#include "app/active_level.h"
#include "app/application_queue.h"
#include "app/application_work.h"
#include "app/frame_timings.h"
#include "app/input/physical/physical_input_batch.h"
#include <ioj/input/logical/actions.h>
#include <ioj/input/physical/button_state.h>
#include <ioj/input/physical/event_kind.h>
#include <ioj/input/physical/physical_key.h>
#include <ioj/levels/control_context.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/player/sim.h>
#include <ioj/vector.h>
#include <ioj/vector_value_math.h>

#include <sandbox/profiling/scope.h>

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <format>
#include <iterator>
#include <string>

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

auto main_menu_buttons(ApplicationQueue& work) -> MenuUiEvent {
    constexpr ImVec2 size{140.f, 0.f};
    auto event{MenuUiEvent::None};
    auto const button = [&](char const* label, MainMenuItem item) {
        auto const clicked{ImGui::Button(label, size)};
        if (ImGui::IsItemActivated()) {
            event = MenuUiEvent::ButtonPressed;
        }

        if (clicked) {
            work.order.push_back(
                item == MainMenuItem::Quit
                    ? ApplicationWork::make_quit()
                    : ApplicationWork::make_navigate(MenuDestination::make_page(item)));
        }
    };

    button("Select Level", MainMenuItem::SelectLevel);
    button("Data Archive", MainMenuItem::DataArchive);
    button("Gameplay", MainMenuItem::Gameplay);
    button("Audio", MainMenuItem::Audio);
    button("Controls", MainMenuItem::Controls);
    button("Accessibility", MainMenuItem::Accessibility);
    button("System", MainMenuItem::System);
    button("Quit", MainMenuItem::Quit);
    return event;
}

auto main_menu(ImVec2 display, ApplicationQueue& work) -> MenuUiEvent {
    constexpr auto flags{ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav};
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(display);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    auto event{MenuUiEvent::None};
    if (ImGui::Begin("Main Menu", nullptr, flags)) {
        event = main_menu_buttons(work);
    }
    ImGui::End();
    ImGui::PopStyleVar();
    return event;
}

void player_hud(ImVec2 display, ActiveLevel const& level) {
    auto const* player{level.simulation.player_ship_simulation()};
    auto const& tables{level.simulation.entity_tables()};
    constexpr auto type{sim::EntityType::PlayerShip};
    if (level.options.control_context != levels::ControlContext::Player || !player ||
        tables.ids(type).empty() || !player->is_alive(tables)) {
        return;
    }

    auto& draw{*ImGui::GetBackgroundDrawList()};
    auto const health{player->health(tables)};
    auto const fraction{static_cast<float>(health.health.value()) /
                        static_cast<float>(health.max_health.value())};
    float const bottom{display.y - 20.f};
    draw.AddRectFilled({18.f, bottom - 12.f}, {222.f, bottom + 2.f}, IM_COL32(12, 18, 24, 220));
    draw.AddRectFilled({20.f, bottom - 10.f},
                       {20.f + 200.f * std::clamp(fraction, 0.f, 1.f), bottom},
                       IM_COL32(70, 220, 145, 255));

    RigidTransform3f const root{tables.orientations(type)[0], tables.locations(type)[0]};
    auto const socket{player->middle_socket() * player->body_transform() * root};
    auto const& camera{level.camera.transform};
    auto const offset{socket.location - camera.location +
                      socket.forward() * player->laser_effective_range()};
    auto const depth{dot(offset, camera.forward())};
    if (depth <= 0.f) {
        return;
    }

    // Match the shader's horizontal 90-degree field of view on both axes.
    auto const scale{display.x * 0.5f / depth};
    auto const x{display.x * 0.5f + scale * dot(offset, camera.transform_vector({0, 1, 0}))};
    auto const y{display.y * 0.5f - scale * dot(offset, camera.transform_vector({0, 0, 1}))};
    draw.AddLine({x - 7.f, y}, {x + 7.f, y}, IM_COL32_WHITE, 2.f);
    draw.AddLine({x, y - 7.f}, {x, y + 7.f}, IM_COL32_WHITE, 2.f);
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

void timing_overlay(ImVec2 display, MenuScreen screen, FrameTimings const& timings) {
    constexpr auto labels{
        "Submissions/s\nTicks/s\nFrame\n\n"
        "CPU\nSimulation\nFrame prep\nFence wait\nDXGI wait\nExtraction\n"
        "Upload\nTLAS prep\nRecording\nSubmission\nPresent\n\n"
        "GPU (completed)\nInstances\nGPU total\nTLAS + UAV\nRay dispatch\nCopy + transitions\n"
        "Clear + transition\nImGui\nPresent transition\n\nBLAS startup"};
    auto const ready{timings.frame_ms > 0.f};
    std::string values;
    values.reserve(288);
    auto const duration = [&](float ms, bool available) {
        if (available) {
            std::format_to(std::back_inserter(values), "\n{:7.3f} ms", ms);
        } else {
            values += "\n     -- ms";
        }
    };

    if (ready) {
        std::format_to(std::back_inserter(values),
                       "{:7.0f}\n{:7.0f}",
                       1000.f / timings.frame_ms,
                       timings.ticks_per_second);
    } else {
        values += "     --\n     --";
    }
    duration(timings.frame_ms, ready);

    values += "\n\n";
    duration(timings.simulation_ms, ready);
    duration(timings.frame_prep_ms, ready);
    duration(timings.fence_wait_ms, ready);
    duration(timings.dxgi_wait_ms, ready);
    duration(timings.extraction_ms, ready);
    duration(timings.upload_ms, ready);
    duration(timings.tlas_prep_ms, ready);
    duration(timings.recording_ms, ready);
    duration(timings.submission_ms, ready);
    duration(timings.present_ms, ready);

    auto const& gpu{timings.gpu};
    auto const completed{gpu.frame != GpuFrame::Unavailable};
    auto const populated{gpu.instance_count != 0};
    values += "\n\n";
    if (completed) {
        std::format_to(std::back_inserter(values), "\n{:7}", gpu.instance_count);
    } else {
        values += "\n     --";
    }
    duration(gpu.total_ms, completed);
    duration(gpu.tlas_ms, populated);
    duration(gpu.dispatch_ms, populated);
    duration(gpu.copy_ms, populated);
    duration(gpu.clear_ms, completed && !populated);
    duration(gpu.imgui_ms, gpu.frame == GpuFrame::WithUi);
    duration(gpu.transition_ms, completed);

    values += "\n";
    duration(timings.blas_startup_ms, completed);

    constexpr float margin{12.f};
    constexpr float padding{8.f};
    auto const label_size{ImGui::CalcTextSize(labels)};
    auto const width{label_size.x + ImGui::CalcTextSize(values.c_str()).x + 3.f * padding};
    auto const left{screen == MenuScreen::Main ? display.x - margin - width : margin};
    auto& draw{*ImGui::GetForegroundDrawList()};
    draw.AddRectFilled({left, margin},
                       {left + width, margin + label_size.y + 2.f * padding},
                       IM_COL32(12, 18, 24, 210));
    draw.AddText({left + padding, margin + padding}, IM_COL32(190, 210, 225, 255), labels);
    draw.AddText(
        {left + label_size.x + 2.f * padding, margin + padding}, IM_COL32_WHITE, values.c_str());
}
}

MenuUi::MenuUi() {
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

void MenuUi::DestroyContext::operator()(ImGuiContext* context) const {
    ImGui::DestroyContext(context);
}

auto MenuUi::draw(MenuScreen screen,
                  WindowSize size,
                  PhysicalInputBatch const& events,
                  float pixel_density,
                  ApplicationQueue& work,
                  ActiveLevel const* level,
                  FrameTimings const* timings) -> MenuFrame {
    if (size.width <= 0 || size.height <= 0) {
        previous_frame_ = {};
        return {};
    }

    auto& io{ImGui::GetIO()};
    io.DisplaySize = {static_cast<float>(size.width), static_cast<float>(size.height)};

    constexpr float minimum_frame_seconds{1e-6f};
    auto const now{std::chrono::steady_clock::now()};
    if (previous_frame_ != std::chrono::steady_clock::time_point{}) {
        auto const elapsed_seconds{std::chrono::duration<float>{now - previous_frame_}.count()};
        io.DeltaTime = std::max(minimum_frame_seconds, elapsed_seconds);
    }
    previous_frame_ = now;

    {
        SANDBOX_PROFILE_SCOPE("ImGui input");
        process_imgui_input(io, events, pixel_density);
    }
    {
        SANDBOX_PROFILE_SCOPE("ImGui::NewFrame");
        ImGui::NewFrame();
    }

    if (level) {
        SANDBOX_PROFILE_SCOPE("Player HUD");
        player_hud(io.DisplaySize, *level);
    }

    auto event{MenuUiEvent::None};
    {
        SANDBOX_PROFILE_SCOPE("Menu construction");
        switch (screen) {
            case MenuScreen::Main:
                event = main_menu(io.DisplaySize, work);
                break;
            case MenuScreen::Pause:
                pause_menu(io.DisplaySize);
                break;
            default:
                break;
        }
    }

    if (timings) {
        SANDBOX_PROFILE_SCOPE("Timing overlay");
        timing_overlay(io.DisplaySize, screen, *timings);
    }

    {
        SANDBOX_PROFILE_SCOPE("ImGui::Render");
        ImGui::Render();
    }
    return {ImGui::GetDrawData(), event};
}
}
