#include <ioj/levels/authoring/game_configuration.h>

#include "reader_diagnostics.h"
#include <ioj/constrained_numbers.h>
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/paths.h>
#include <ioj/s7/record_reader.h>
#include <ioj/s7/sources.h>
#include <ioj/s7/writer.h>
#include <ioj/settings/application_settings.h>
#include <ioj/settings/controls_settings_reader.h>
#include <ioj/settings/game_settings.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/setting_control_kind.h>
#include <ioj/settings/video_settings_reader.h>

#include <lispb/sexpr_renderer.h>

#include <cmath>
#include <concepts>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace ioj::levels::authoring {
namespace {
template <class T>
auto read_config(s7::S7Sources& sources,
                 std::string_view script_root,
                 std::string_view path,
                 char const* export_name) -> std::expected<T, std::string> {
    using ConfigResult = std::expected<T, std::string>;

    auto ast{read_script_file(sources, path, script_root, export_name)};
    if (!ast) {
        return err<ConfigResult>(format_diagnostics(ast.error()));
    }

    auto result{s7::read<T>(*ast, ast->root, export_name)};
    if (!result) {
        return err<ConfigResult>(
            std::format("{}: {}", path, format_diagnostics(detail::diagnostics(result.error()))));
    }

    return ok<ConfigResult>(std::move(*result));
}

auto preference_field(GameSetting id) -> std::string_view {
    switch (id) {
        case GameSetting::ResolutionScale:
            return "video.resolution-scale";
        case GameSetting::MasterVolume:
            return "audio.master-volume";
        case GameSetting::MusicVolume:
            return "audio.music-volume";
        case GameSetting::SfxVolume:
            return "audio.sfx-volume";
        case GameSetting::UIVolume:
            return "audio.ui-volume";
        case GameSetting::MouseTurnSensitivity:
            return "controls.mouse-turn-sensitivity";
        case GameSetting::GamepadTurnSensitivity:
            return "controls.gamepad-turn-sensitivity";
        case GameSetting::GamepadTurnDeadZone:
            return "controls.gamepad-turn-dead-zone";
        default:
            return game_setting_descriptor(id).label;
    }
}

auto read_preferences(s7::S7Sources& sources,
                      std::string_view script_root,
                      std::string_view path,
                      ScreenResolution desktop) -> std::expected<GameSettingsState, std::string> {
    auto state{read_config<GameSettingsState>(sources, script_root, path, "preferences")};
    if (!state) {
        return state;
    }

    auto& resolution{state->video.resolution};
    if (resolution == ScreenResolution{}) {
        resolution = desktop;
    } else if (resolution.width <= 0 || resolution.height <= 0) {
        return std::unexpected{std::format("{}: preferences.video.resolution.{} must be positive",
                                           path,
                                           resolution.width <= 0 ? "width" : "height")};
    }

    if (!NonNegativeFinite<float>::valid(state->video.frame_rate_limit)) {
        return std::unexpected{std::format(
            "{}: preferences.video.frame-rate-limit must be finite and nonnegative", path)};
    }

    for (auto const& descriptor : game_setting_descriptors()) {
        if (descriptor.control_kind != SettingControlKind::FloatRange) {
            continue;
        }

        auto const minimum{static_cast<float>(descriptor.minimum)};
        auto const maximum{static_cast<float>(descriptor.maximum)};
        auto const valid{visit_game_setting(
            descriptor.id,
            [&](auto value) {
                if constexpr (std::same_as<decltype(value), float>) {
                    return std::isfinite(value) && value >= minimum && value <= maximum;
                } else {
                    return false;
                }
            },
            *state)};
        if (!valid) {
            return std::unexpected{std::format("{}: preferences.{} must be finite and in [{}, {}]",
                                               path,
                                               preference_field(descriptor.id),
                                               minimum,
                                               maximum)};
        }
    }

    return state;
}

}

auto read_application_settings(s7::S7Sources& sources, std::string_view script_root)
    -> ApplicationSettingsResult {
    FrameArray<char> buffer;
    auto const path{paths::join(script_root, "Settings/application.scm", buffer)};
    auto settings{read_config<ApplicationSettings>(sources, script_root, path, "app-settings")};
    if (settings && settings->observer.speed_step.get() > settings->observer.max_speed.get()) {
        return err<ApplicationSettingsResult>(
            std::format("{}: observer speed-step exceeds max-speed", path));
    }

    return settings;
}

auto read_user_settings(s7::S7Sources& sources,
                        std::string_view script_root,
                        FileId personal_file,
                        ScreenResolution desktop) -> UserSettingsResult {
    FrameArray<char> buffer;
    auto const path{paths::join(script_root, "Settings/user-defaults.scm", buffer)};
    auto defaults{read_preferences(sources, script_root, path, desktop)};
    if (!defaults) {
        return err<UserSettingsResult>(std::move(defaults.error()));
    }

    auto& files{sources.files()};
    auto const personal_path{files.path(personal_file)};
    auto applied{read_preferences(sources, script_root, personal_path, desktop)};
    if (!applied) {
        // An import can be missing even when the personal file exists.
        auto const attributes{files.attributes(personal_file)};
        if (attributes || !is_missing(attributes.error())) {
            return err<UserSettingsResult>(std::move(applied.error()));
        }

        auto created{save_user_settings(files, personal_file, *defaults, *defaults)};
        if (!created) {
            return err<UserSettingsResult>(std::move(created.error()));
        }

        applied = read_preferences(sources, script_root, personal_path, desktop);
        if (!applied) {
            return err<UserSettingsResult>(std::move(applied.error()));
        }
    }

    return ok<UserSettingsResult>(*defaults, *applied);
}

auto save_user_settings(FileManager& files,
                        FileId personal_file,
                        GameSettingsState const& state,
                        GameSettingsState const& defaults) -> SavePreferencesResult {
    s7::SExprIR ir;
    auto form{ir.form("copy-with", {ir.atom("defaults")})};
    auto const overrides{
        [&](auto const& self, auto& parent, auto const& value, auto const& original) -> bool {
            bool changed{};
            s7::for_each_record_field(
                [&]<typename Field>(std::string_view key, Field const& member, Field const& base) {
                    auto node{ir.form(std::format(":{}", key))};
                    if constexpr (s7::Record<Field> &&
                                  !requires { s7::RecordSchema<Field>::positional; }) {
                        if (!self(self, node, member, base)) {
                            return;
                        }
                    } else {
                        if (member == base) {
                            return;
                        }
                        node.add(s7::write(ir, member));
                    }

                    parent.add(node.build());
                    changed = true;
                },
                value,
                original);
            return changed;
        }};
    overrides(overrides, form, state, defaults);
    lispb::SExprRenderer renderer{ir};
    auto const path{files.path(personal_file)};
    auto const parent{paths::parent(path)};
    if (!parent.empty()) {
        if (auto result{files.create_directories(files.register_path(parent))}; !result) {
            return std::unexpected{std::format("{}: {} failed (Windows error {})",
                                               parent,
                                               result.error().operation,
                                               result.error().code)};
        }
    }

    return files
        .write(personal_file,
               std::format(R"SCM((export preferences)
(import "Libraries/records.scm" copy-with)
(import "Libraries/constructors.scm" screen-resolution)
(import "Settings/user-defaults.scm" (preferences defaults))
(define preferences {})
)SCM",
                           renderer.render(form.build())))
        .transform_error([path](FileError error) {
            return std::format(
                "{}: {} failed (Windows error {})", path, error.operation, error.code);
        });
}
}
