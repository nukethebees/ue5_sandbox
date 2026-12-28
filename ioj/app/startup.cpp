#include "app/startup.h"

#include "app/application.h"
#include "app/application_errors.h"
#include "app/cli_args.h"
#include "app/window.h"
#include <ioj/files.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/player_settings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_video.h>

#include <expected>
#include <filesystem>
#include <format>
#include <memory_resource>
#include <print>
#include <system_error>
#include <utility>

namespace ioj {
namespace {
struct SdlLifetime {
    ~SdlLifetime() { SDL_Quit(); }
};

auto reset_player_data(PlayerResets targets,
                       std::filesystem::path const& settings_path,
                       std::filesystem::path const& save_directory,
                       ApplicationErrors& errors) -> ApplicationResult {
    std::error_code error;
    if (targets.preferences()) {
        std::filesystem::remove(settings_path, error);
        if (error) {
            return std::unexpected{errors.add(ApplicationError::LoadSettings,
                                              std::format("Removing preferences {}: {}",
                                                          path_to_utf8(settings_path),
                                                          error.message()))};
        }
    }

    if (targets.profiles()) {
        std::filesystem::remove_all(save_directory, error);
        if (error) {
            return std::unexpected{errors.add(ApplicationError::OpenProfiles,
                                              std::format("Removing profile saves {}: {}",
                                                          path_to_utf8(save_directory),
                                                          error.message()))};
        }
    }

    return {};
}

}
auto run_game(CliArgs args, ApplicationErrors& errors) -> ApplicationResult {
    using enum ApplicationError;

    if (args.command == CliCommand::Observe || args.command == CliCommand::Play) {
        args.level = std::filesystem::absolute(args.level).lexically_normal();
        if (!std::filesystem::is_regular_file(args.level)) {
            return std::unexpected{errors.add(
                LoadLevel, std::format("Level file does not exist: {}", path_to_utf8(args.level)))};
        }
    }

    SDL_SetMainReady();
    SdlLifetime const sdl;
    auto const* base{SDL_GetBasePath()};
    if (!base) {
        return std::unexpected{errors.add(LocateFiles, SDL_GetError())};
    }

    std::filesystem::path const executable_directory{reinterpret_cast<char8_t const*>(base)};
    auto const user_data{executable_directory / "UserData"};
    auto const settings_path{user_data / "preferences.scm"};
    auto const save_directory{user_data / "Profiles"};
    if (args.command == CliCommand::Reset) {
        return reset_player_data(args.resets, settings_path, save_directory, errors);
    }

    std::filesystem::path const scripts_directory{IOJ_LEVEL_SCRIPTS};
    auto profile_manager{profiles::ProfileManager::open(save_directory, scripts_directory)};
    if (!profile_manager) {
        return std::unexpected{errors.add(
            OpenProfiles,
            std::format("{} in {}", profile_manager.error(), path_to_utf8(save_directory)))};
    }

    s7::S7Sources sources;
    PlayerSettings settings;
    if (auto result{settings.load(sources, scripts_directory, settings_path)}; !result) {
        return std::unexpected{errors.add(LoadSettings, std::move(result.error()))};
    }

    if (settings.application().print_save_data) {
        std::println("Native save profile {}: {} profiles, {} outcomes",
                     profile_manager->active_profile_id(),
                     profile_manager->profile_ids().size(),
                     profile_manager->active_records().size());
    }

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        return std::unexpected{errors.add(InitializeSdl, SDL_GetError())};
    }

    auto const on_top{args.display_mode == DisplayMode::WindowedOnTop};
    SDL_WindowFlags flags{};
    if (on_top) {
        if (!SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0")) {
            return std::unexpected{errors.add(ConfigureWindow, "Cannot disable window activation")};
        }
        flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_ALWAYS_ON_TOP;
    }

    Window window{SDL_CreateWindow("Isle of Jebbers", window_size.width, window_size.height, flags),
                  SDL_DestroyWindow};
    if (!window) {
        return std::unexpected{errors.add(ConfigureWindow, SDL_GetError())};
    }

    if (on_top) {
        auto const display{SDL_GetPrimaryDisplay()};
        SDL_Rect bounds{};
        int left{};
        int bottom{};
        if (!display || !SDL_GetDisplayUsableBounds(display, &bounds) ||
            !SDL_GetWindowBordersSize(window.get(), nullptr, &left, &bottom, nullptr)) {
            return std::unexpected{errors.add(ConfigureWindow, SDL_GetError())};
        }

        // SDL positions the client area. Align the outer frame with the work area.
        auto const x{bounds.x + left};
        auto const y{bounds.y + bounds.h - window_size.height - bottom};
        if (!SDL_SetWindowPosition(window.get(), x, y) || !SDL_ShowWindow(window.get())) {
            return std::unexpected{errors.add(ConfigureWindow, SDL_GetError())};
        }
    }

    Application application{errors,
                            *std::pmr::new_delete_resource(),
                            std::move(window),
                            std::move(sources),
                            std::move(settings),
                            std::move(*profile_manager),
                            scripts_directory};
    return application.run(args, executable_directory);
}
}
