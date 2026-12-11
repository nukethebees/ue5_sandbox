#pragma once

#include <ioj/sim/entities/entity_id.h>
#include <ioj/vector.h>

#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

struct SDL_Window;

namespace ioj::settings {
struct SettingsValues;
}
namespace ioj::sim {
struct LevelSim;
}

namespace ioj {
enum class DiagnosticWindowEvent;

class DiagnosticsWindow {
  public:
    DiagnosticsWindow();
    ~DiagnosticsWindow();
    DiagnosticsWindow(DiagnosticsWindow const&) = delete;
    auto operator=(DiagnosticsWindow const&) -> DiagnosticsWindow& = delete;

    auto show(std::filesystem::path const& local_directory, bool focus = true)
        -> std::expected<void, std::string>;
    auto show_statistics(std::filesystem::path const& local_directory)
        -> std::expected<void, std::string>;
    void hide();
    auto visible() const -> bool;
    auto prepare_event(SDL_Window* target, DiagnosticWindowEvent event) -> bool;
    void draw(sim::LevelSim const& level,
              settings::SettingsValues const& settings,
              std::optional<Vector3d> observer_position,
              sim::EntityId selected_entity);

  private:
    struct State;
    std::unique_ptr<State> state_;
};
}
