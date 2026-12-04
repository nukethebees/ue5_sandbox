#include "player/diagnostics_window.h"

#include "player/diagnostics_influence.h"
#include "player/diagnostics_stats.h"
#include "player/windows/window.h"
#include <ioj/settings/debug_window.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/tasks/task_manager.h>

#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_sdlrenderer3.h>
#include <imgui.h>
#include <implot.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <fstream>
#include <optional>
#include <system_error>
#include <utility>

namespace ioj {
namespace {
auto initial_placement(std::filesystem::path const& settings_path) -> SDL_Rect {
    SDL_Rect work_area{};
    SDL_Rect position{SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1000, 720};
    if (!SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &work_area)) {
        return position;
    }

    SDL_Rect saved{};
    std::ifstream input{settings_path};
    std::int64_t largest_overlap{};
    if (input >> saved.x >> saved.y >> saved.w >> saved.h && saved.w > 0 && saved.h > 0) {
        int display_count{};
        std::unique_ptr<SDL_DisplayID[], decltype(&SDL_free)> const displays{
            SDL_GetDisplays(&display_count), SDL_free};
        for (int i{}; i < display_count; ++i) {
            SDL_Rect bounds{};
            if (!SDL_GetDisplayUsableBounds(displays[i], &bounds)) {
                continue;
            }

            auto const overlap_axis{[](std::int64_t a, int length_a, std::int64_t b, int length_b) {
                return std::max<std::int64_t>(
                    0, std::min(a + length_a, b + length_b) - std::max(a, b));
            }};
            auto const overlap{overlap_axis(saved.x, saved.w, bounds.x, bounds.w) *
                               overlap_axis(saved.y, saved.h, bounds.y, bounds.h)};
            if (overlap > largest_overlap) {
                work_area = bounds;
                largest_overlap = overlap;
            }
        }
        position.w = saved.w;
        position.h = saved.h;
    }

    position.w = std::clamp(position.w, std::min(480, work_area.w), work_area.w);
    position.h = std::clamp(position.h, std::min(320, work_area.h), work_area.h);
    if (largest_overlap > 0) {
        position.x = std::clamp(saved.x, work_area.x, work_area.x + work_area.w - position.w);
        position.y = std::clamp(saved.y, work_area.y, work_area.y + work_area.h - position.h);
    } else {
        position.x = work_area.x + (work_area.w - position.w) / 2;
        position.y = work_area.y + (work_area.h - position.h) / 2;
    }
    return position;
}
}

struct DiagnosticsWindow::State {
    ~State() {
        if (imgui) {
            make_current();
            if (renderer_ready) {
                ImGui_ImplSDLRenderer3_Shutdown();
            }
            if (platform_ready) {
                ImGui_ImplSDL3_Shutdown();
            }
            ImPlot::DestroyContext(plot);
            ImGui::DestroyContext(imgui);
        }
        if (renderer) {
            SDL_DestroyRenderer(renderer);
        }
        if (window) {
            if (auto result{set_diagnostics_taskbar_entry(window, false)}; !result) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s", result.error().c_str());
            }
            SDL_DestroyWindow(window);
        }
    }

    void make_current() const {
        ImGui::SetCurrentContext(imgui);
        ImPlot::SetCurrentContext(plot);
    }

    void save_placement() {
        if (!window || (SDL_GetWindowFlags(window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED))) {
            return;
        }
        SDL_Rect bounds{};
        if (!SDL_GetWindowPosition(window, &bounds.x, &bounds.y) ||
            !SDL_GetWindowSize(window, &bounds.w, &bounds.h)) {
            return;
        }
        std::error_code error;
        std::filesystem::create_directories(settings_path.parent_path(), error);
        std::ofstream output{settings_path};
        if (!(output << bounds.x << ' ' << bounds.y << ' ' << bounds.w << ' ' << bounds.h
                     << '\n')) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Could not save diagnostics window placement.");
        }
        placement_dirty = false;
    }

    SDL_Window* window{};
    SDL_Renderer* renderer{};
    ImGuiContext* imgui{};
    ImPlotContext* plot{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
    bool platform_ready{};
    bool renderer_ready{};
    bool placement_dirty{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    std::chrono::steady_clock::time_point last_placement_change{};
    std::filesystem::path settings_path;
    DiagnosticsInfluence influence;
};

DiagnosticsWindow::DiagnosticsWindow() = default;
DiagnosticsWindow::~DiagnosticsWindow() {
    if (state_) {
        state_->save_placement();
    }
}

auto DiagnosticsWindow::show(std::filesystem::path const& local_directory, bool const focus)
    -> std::expected<void, std::string> {
    if (!state_) {
        auto state{std::make_unique<State>()};
        state->settings_path = local_directory / "diagnostics-window.txt";
        auto const placement{initial_placement(state->settings_path)};
        auto const flags{SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY};
        state->window = SDL_CreateWindow("Isle of Jebbers Diagnostics",
                                         placement.w,
                                         placement.h,
                                         focus ? flags : flags | SDL_WINDOW_NOT_FOCUSABLE);
        if (!state->window || !SDL_SetWindowPosition(state->window, placement.x, placement.y)) {
            return std::unexpected{std::format("Creating diagnostics window: {}", SDL_GetError())};
        }
        if (auto result{set_diagnostics_taskbar_entry(state->window, true)}; !result) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s", result.error().c_str());
        }
        state->renderer = SDL_CreateRenderer(state->window, nullptr);
        if (!state->renderer) {
            return std::unexpected{
                std::format("Creating diagnostics renderer: {}", SDL_GetError())};
        }

        IMGUI_CHECKVERSION();
        state->imgui = ImGui::CreateContext();
        ImGui::SetCurrentContext(state->imgui);
        state->plot = ImPlot::CreateContext();
        auto& io{ImGui::GetIO()};
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::StyleColorsDark();
        state->platform_ready = ImGui_ImplSDL3_InitForSDLRenderer(state->window, state->renderer);
        if (!state->platform_ready) {
            return std::unexpected{
                std::format("Starting diagnostics SDL input: {}", SDL_GetError())};
        }
        ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);
        state->renderer_ready = ImGui_ImplSDLRenderer3_Init(state->renderer);
        if (!state->renderer_ready) {
            return std::unexpected{
                std::format("Starting diagnostics ImGui renderer: {}", SDL_GetError())};
        }
        state_ = std::move(state);
    }

    if ((!focus && !SDL_SetWindowFocusable(state_->window, false)) ||
        !SDL_ShowWindow(state_->window) || !SDL_SetWindowFocusable(state_->window, true) ||
        (focus && !SDL_RaiseWindow(state_->window))) {
        return std::unexpected{std::format("Showing diagnostics window: {}", SDL_GetError())};
    }
    return {};
}

void DiagnosticsWindow::hide() {
    if (state_) {
        state_->influence.reset_cache();
    }
    if (visible()) {
        state_->save_placement();
        SDL_HideWindow(state_->window);
    }
}

auto DiagnosticsWindow::visible() const -> bool {
    return state_ && !(SDL_GetWindowFlags(state_->window) & SDL_WINDOW_HIDDEN);
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union"
#pragma clang diagnostic ignored "-Wioj-union-access"
#endif
auto DiagnosticsWindow::process_event(SDL_Event const& event) -> bool {
    if (!state_ || SDL_GetWindowFromEvent(&event) != state_->window) {
        return false;
    }
    state_->make_current();
    ImGui_ImplSDL3_ProcessEvent(&event);
    switch (event.type) {
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            hide();
            break;
        case SDL_EVENT_WINDOW_MOVED:
        case SDL_EVENT_WINDOW_RESIZED:
            state_->placement_dirty = true;
            state_->last_placement_change = std::chrono::steady_clock::now();
            break;
        default:
            break;
    }
    return true;
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

void DiagnosticsWindow::draw(sim::LevelSim const& level, settings::DebugWindow const& settings) {
    if (!visible() || (SDL_GetWindowFlags(state_->window) & SDL_WINDOW_MINIMIZED)) {
        return;
    }
    if (state_->placement_dirty &&
        std::chrono::steady_clock::now() - state_->last_placement_change >=
            std::chrono::milliseconds{250}) {
        state_->save_placement();
    }
    state_->make_current();
    auto& io{ImGui::GetIO()};
    if (SDL_GetMouseFocus() == state_->window) {
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    } else {
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    }
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(io.DisplaySize);
    constexpr auto flags{ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings};
    if (ImGui::Begin("Diagnostics", nullptr, flags)) {
        ImGui::SeparatorText("Statistics");
        draw_diagnostics_stats(level);
        ImGui::SeparatorText("Influence");
        std::optional<Vector3d> player_position;
        if (auto const* player{level.player_ship_simulation()}) {
            player_position = player->physical_state().transform.location;
        }
        state_->influence.draw(level.task_manager().influence_grid(),
                               player_position,
                               Vector3d{settings.influence_view_size_km});
    }
    ImGui::End();
    ImGui::Render();
    SDL_SetRenderScale(
        state_->renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    SDL_SetRenderDrawColor(state_->renderer, 25, 26, 29, 255);
    SDL_RenderClear(state_->renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), state_->renderer);
    SDL_RenderPresent(state_->renderer);
}
}
