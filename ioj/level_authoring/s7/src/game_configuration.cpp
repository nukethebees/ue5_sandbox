#include <ioj/levels/authoring/game_configuration.h>

#include <ioj/constrained_numbers.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/script_file.h>
#include <ioj/paths.h>
#include <ioj/require.h>
#include <ioj/s7/record_reader.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/application_settings.h>
#include <ioj/settings/controls_settings_reader.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/video_settings_reader.h>

#include <string_view>

namespace ioj::levels::authoring {
namespace {
template <class T>
auto read_config(s7::S7Sources& sources,
                 std::string_view script_root,
                 std::string_view path,
                 char const* export_name) -> T {
    auto ast{read_script_file(sources, path, script_root, export_name)};
    return s7::read<T>(ast, ast.root);
}

auto read_preferences(s7::S7Sources& sources,
                      std::string_view script_root,
                      std::string_view path,
                      ScreenResolution desktop) -> GameSettingsState {
    auto state{read_config<GameSettingsState>(sources, script_root, path, "preferences")};
    auto& resolution{state.video.resolution};
    if (resolution == ScreenResolution{}) {
        resolution = desktop;
    } else {
        require(resolution.width > 0 && resolution.height > 0, "Invalid screen resolution");
    }
    require(NonNegativeFinite<float>::valid(state.video.frame_rate_limit),
            "Invalid frame rate limit");

    auto const check = [](float value, float minimum, float maximum) {
        require(value >= minimum && value <= maximum, "Preference outside allowed range");
    };
    check(state.video.resolution_scale, 50.f, 100.f);
    check(state.audio.master_volume, 0.f, 1.f);
    check(state.audio.music_volume, 0.f, 1.f);
    check(state.audio.sfx_volume, 0.f, 1.f);
    check(state.audio.ui_volume, 0.f, 1.f);
    check(state.controls.mouse_turn_sensitivity, 0.01f, 2.f);
    check(state.controls.gamepad_turn_sensitivity, 0.25f, 2.f);
    check(state.controls.gamepad_turn_dead_zone, 0.f, 0.5f);

    return state;
}

}

auto read_application_settings(s7::S7Sources& sources, std::string_view script_root)
    -> ApplicationSettings {
    FrameArray<char> buffer;
    auto const path{paths::join(script_root, "Settings/application.scm", buffer)};
    auto settings{read_config<ApplicationSettings>(sources, script_root, path, "app-settings")};
    require(settings.observer.speed_step.get() <= settings.observer.max_speed.get(),
            "Observer speed step exceeds maximum");
    return settings;
}

auto read_user_settings(s7::S7Sources& sources,
                        std::string_view script_root,
                        FileId personal_file,
                        ScreenResolution desktop) -> GameSettingsState {
    auto& files{sources.files()};
    auto const attributes{files.attributes(personal_file)};
    if (!attributes) {
        require(is_missing(attributes.error()), "Cannot inspect preferences");
        FrameArray<char> buffer;
        auto const defaults{paths::join(script_root, "Settings/user-defaults.scm", buffer)};
        auto state{read_preferences(sources, script_root, defaults, desktop)};
        auto const path{files.path(personal_file)};
        auto const parent{paths::parent(path)};
        if (!parent.empty()) {
            require(files.create_directories(files.register_path(parent)).has_value(),
                    "Cannot create preferences directory");
        }
        require(files
                    .write(personal_file,
                           R"SCM((export preferences)
(import "Libraries/records.scm" copy-with)
(import "Libraries/constructors.scm" screen-resolution)
(import "Settings/user-defaults.scm" (preferences defaults))
(define preferences (copy-with defaults))
)SCM")
                    .has_value(),
                "Cannot save preferences");
        return state;
    }
    return read_preferences(sources, script_root, files.path(personal_file), desktop);
}
}
