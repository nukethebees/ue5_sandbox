#include "player/diagnostics_window.h"

#include "player/diagnostics_influence.h"
#include "player/diagnostics_stats.h"
#include "player/windows/window.h"
#include <ioj/settings/settings_values.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/tasks/task_manager.h>

#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_sdlrenderer3.h>
#include <imgui.h>
#include <implot.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <format>
#include <fstream>
#include <optional>
#include <system_error>
#include <utility>

namespace ioj {
namespace {
enum class PanelKind { Statistics, Influence };

struct PanelSettings {
    PanelKind kind;
    char const* title;
    char const* placement_file;
    wchar_t const* app_id;
};

constexpr std::array panel_settings{
    PanelSettings{PanelKind::Statistics,
                  "Isle of Jebbers Statistics",
                  "diagnostics-window.txt",
                  L"NukeTheBees.IsleOfJebbers.Diagnostics"},
    PanelSettings{PanelKind::Influence,
                  "Isle of Jebbers Influence",
                  "influence-window.txt",
                  L"NukeTheBees.IsleOfJebbers.Influence"},
};

auto initial_placement(std::filesystem::path const& settings_path, PanelKind kind) -> SDL_Rect {
    SDL_Rect work_area{};
    SDL_Rect position{SDL_WINDOWPOS_CENTERED,
                      SDL_WINDOWPOS_CENTERED,
                      kind == PanelKind::Statistics ? 560 : 800,
                      640};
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
    }

    if (largest_overlap > 0) {
        position.w = std::clamp(saved.w, std::min(320, work_area.w), work_area.w);
        position.h = std::clamp(saved.h, std::min(200, work_area.h), work_area.h);
        position.x = std::clamp(saved.x, work_area.x, work_area.x + work_area.w - position.w);
        position.y = std::clamp(saved.y, work_area.y, work_area.y + work_area.h - position.h);
        return position;
    }

    auto const gap{std::min(24, work_area.w / 16)};
    auto const combined{std::min(1360, work_area.w - 3 * gap)};
    position.h = std::min(position.h, std::max(1, work_area.h - 80));
    position.y = work_area.y + (work_area.h - position.h) / 2;
    if (combined >= 760) {
        auto const stats_width{combined * 7 / 17};
        auto const left{work_area.x + (work_area.w - combined - gap) / 2};
        position.w = kind == PanelKind::Statistics ? stats_width : combined - stats_width;
        position.x = kind == PanelKind::Statistics ? left : left + stats_width + gap;
    } else {
        position.w = std::min(position.w, std::max(1, work_area.w - 3 * gap));
        auto const offset{kind == PanelKind::Statistics ? -gap / 2 : gap / 2};
        position.x = work_area.x + (work_area.w - position.w) / 2 + offset;
        position.y += offset;
    }
    return position;
}

struct Panel {
    explicit Panel(PanelSettings config)
        : description{config} {}
    ~Panel() {
        save_placement();
        if (imgui) {
            make_current();
            if (renderer_ready) {
                ImGui_ImplSDLRenderer3_Shutdown();
            }
            if (platform_ready) {
                ImGui_ImplSDL3_Shutdown();
            }
            if (plot) {
                ImPlot::DestroyContext(plot);
            }
            ImGui::DestroyContext(imgui);
        }
        if (renderer) {
            SDL_DestroyRenderer(renderer);
        }
        if (window) {
            if (auto result{set_diagnostics_taskbar_entry(window, false, description.app_id)};
                !result) {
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
                        "Could not save placement for %s.",
                        description.title);
        }
        placement_dirty = false;
    }

    auto visible() const -> bool {
        return window && !(SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN);
    }
    void hide() {
        if (visible()) {
            save_placement();
            SDL_HideWindow(window);
        }
    }
    void draw(sim::LevelSim const& level,
              settings::SettingsValues const& config,
              DiagnosticsInfluence& influence,
              std::optional<Vector3d> focus_position,
              sim::EntityId selected_entity);

    PanelSettings description;
    DiagnosticsStats stats;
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
    bool closed_by_user{};
    bool scroll_to_selection{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    std::chrono::steady_clock::time_point last_placement_change{};
    std::chrono::steady_clock::time_point last_frame{};
    std::filesystem::path settings_path;
};
auto show_panel(std::unique_ptr<Panel>& panel,
                PanelSettings settings,
                std::filesystem::path const& local_directory,
                bool focus) -> std::expected<void, std::string> {
    if (!panel) {
        auto state{std::make_unique<Panel>(settings)};
        state->settings_path = local_directory / settings.placement_file;
        auto const placement{initial_placement(state->settings_path, settings.kind)};
        auto const flags{SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY};
        state->window = SDL_CreateWindow(settings.title,
                                         placement.w,
                                         placement.h,
                                         focus ? flags : flags | SDL_WINDOW_NOT_FOCUSABLE);
        if (!state->window || !SDL_SetWindowPosition(state->window, placement.x, placement.y)) {
            return std::unexpected{std::format("Creating diagnostics window: {}", SDL_GetError())};
        }
        if (auto result{set_diagnostics_taskbar_entry(state->window, true, settings.app_id)};
            !result) {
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
        if (settings.kind == PanelKind::Influence) {
            state->plot = ImPlot::CreateContext();
        }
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
        panel = std::move(state);
    }

    auto* const window{panel->window};
    if ((!focus && !SDL_SetWindowFocusable(window, false)) || !SDL_ShowWindow(window) ||
        ((SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) && !SDL_RestoreWindow(window)) ||
        !SDL_SetWindowFocusable(window, true) || (focus && !SDL_RaiseWindow(window))) {
        return std::unexpected{std::format("Showing diagnostics window: {}", SDL_GetError())};
    }
    return {};
}

}

struct DiagnosticsWindow::State {
    std::array<std::unique_ptr<Panel>, panel_settings.size()> panels;
    DiagnosticsInfluence influence;
};

DiagnosticsWindow::DiagnosticsWindow() = default;
DiagnosticsWindow::~DiagnosticsWindow() = default;

auto DiagnosticsWindow::show(std::filesystem::path const& local_directory, bool const focus)
    -> std::expected<void, std::string> {
    if (!state_) {
        state_ = std::make_unique<State>();
    }
    for (std::size_t i{}; i < state_->panels.size(); ++i) {
        auto& panel{state_->panels[i]};
        if (panel && panel->closed_by_user && !focus) {
            continue;
        }
        if (auto result{show_panel(panel, panel_settings[i], local_directory, focus)}; !result) {
            return result;
        }
        panel->closed_by_user = false;
    }
    return {};
}

auto DiagnosticsWindow::show_statistics(std::filesystem::path const& local_directory)
    -> std::expected<void, std::string> {
    if (!state_) {
        state_ = std::make_unique<State>();
    }

    constexpr auto index{static_cast<std::size_t>(PanelKind::Statistics)};
    auto& panel{state_->panels[index]};
    if (!panel || !panel->visible() || (SDL_GetWindowFlags(panel->window) & SDL_WINDOW_MINIMIZED)) {
        if (auto result{show_panel(panel, panel_settings[index], local_directory, false)};
            !result) {
            return result;
        }
    }
    panel->closed_by_user = false;
    panel->scroll_to_selection = true;
    return {};
}

void DiagnosticsWindow::hide() {
    if (state_) {
        state_->influence.reset_cache();
        for (auto& panel : state_->panels) {
            if (panel) {
                panel->hide();
                panel->stats.sampled_at = {};
            }
        }
    }
}

auto DiagnosticsWindow::visible() const -> bool {
    return state_ && std::ranges::any_of(state_->panels, [](auto const& panel) {
               return panel && panel->visible();
           });
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union"
#pragma clang diagnostic ignored "-Wioj-union-access"
#endif
auto DiagnosticsWindow::process_event(SDL_Event const& event) -> bool {
    if (!state_) {
        return false;
    }
    auto* const target{SDL_GetWindowFromEvent(&event)};
    auto const found{std::ranges::find_if(
        state_->panels, [target](auto const& panel) { return panel && panel->window == target; })};
    if (found == state_->panels.end()) {
        return false;
    }
    auto& panel{**found};
    panel.make_current();
    ImGui_ImplSDL3_ProcessEvent(&event);
    switch (event.type) {
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            panel.closed_by_user = true;
            panel.hide();
            break;
        case SDL_EVENT_WINDOW_MOVED:
        case SDL_EVENT_WINDOW_RESIZED:
            panel.placement_dirty = true;
            panel.last_placement_change = std::chrono::steady_clock::now();
            break;
        default:
            break;
    }
    return true;
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

void Panel::draw(sim::LevelSim const& level,
                 settings::SettingsValues const& config,
                 DiagnosticsInfluence& influence,
                 std::optional<Vector3d> focus_position,
                 sim::EntityId selected_entity) {
    if (!visible() || (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) {
        if (description.kind == PanelKind::Statistics) {
            stats.suspend(level);
        }
        return;
    }
    auto const now{std::chrono::steady_clock::now()};
    if (placement_dirty && now - last_placement_change >= std::chrono::milliseconds{250}) {
        save_placement();
    }
    make_current();
    auto& io{ImGui::GetIO()};
    if (SDL_GetMouseFocus() == window) {
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    } else {
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    }
    ImGui_ImplSDLRenderer3_NewFrame();
    if (SDL_GetKeyboardFocus() == window) {
        ImGui_ImplSDL3_NewFrame();
    } else {
        // The SDL platform backend updates process-wide mouse capture and IME. Only the focused
        // window may do that; passive windows still need current display metrics to render.
        int width{};
        int height{};
        int pixels_x{};
        int pixels_y{};
        SDL_GetWindowSize(window, &width, &height);
        SDL_GetWindowSizeInPixels(window, &pixels_x, &pixels_y);
        if (width <= 0 || height <= 0) {
            return;
        }
        io.DisplaySize = {static_cast<float>(width), static_cast<float>(height)};
        io.DisplayFramebufferScale = {static_cast<float>(pixels_x) / width,
                                      static_cast<float>(pixels_y) / height};
    }
    if (last_frame != std::chrono::steady_clock::time_point{}) {
        io.DeltaTime =
            std::clamp(std::chrono::duration<float>{now - last_frame}.count(), 0.000001f, 0.1f);
    }
    last_frame = now;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({0.f, 0.f});
    ImGui::SetNextWindowSize(io.DisplaySize);
    if (std::exchange(scroll_to_selection, false)) {
        ImGui::SetNextWindowScroll({-1.f, 0.f});
    }
    constexpr auto flags{ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings};
    if (ImGui::Begin(description.title, nullptr, flags)) {
        if (description.kind == PanelKind::Statistics) {
            stats.draw(level, now, selected_entity);
        } else if (focus_position) {
            influence.draw(level.task_manager().influence_grid(),
                           config.presentation.team_colours,
                           *focus_position,
                           Vector3d{config.debug_window.influence_view_size_km},
                           config.debug_window.influence_slice_count);
        } else {
            ImGui::TextUnformatted("Waiting for the observer camera");
        }
    }
    ImGui::End();
    ImGui::Render();
    SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    SDL_SetRenderDrawColor(renderer, 25, 26, 29, 255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_RenderPresent(renderer);
}

void DiagnosticsWindow::draw(sim::LevelSim const& level,
                             settings::SettingsValues const& settings,
                             std::optional<Vector3d> observer_position,
                             sim::EntityId selected_entity) {
    if (!state_) {
        return;
    }

    auto focus_position{observer_position};
    if (auto const* player{level.player_ship_simulation()}) {
        focus_position = player->physical_state().transform.location;
    }

    Panel* focused{};
    auto* const keyboard_focus{SDL_GetKeyboardFocus()};
    for (auto const& panel : state_->panels) {
        if (!panel) {
            continue;
        }
        if (panel->window == keyboard_focus) {
            focused = panel.get();
        } else {
            panel->draw(level, settings, state_->influence, focus_position, selected_entity);
        }
    }
    if (focused) {
        focused->draw(level, settings, state_->influence, focus_position, selected_entity);
    }
}
}
