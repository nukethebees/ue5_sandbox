#include <ioj/levels/authoring/game_configuration.h>

#include <ioj/constrained_numbers.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/paths.h>
#include <ioj/require.h>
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
#include <ioj/string_storage.h>

#include <lispb/sexpr_renderer.h>

#include <cmath>
#include <concepts>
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
            state)};
        require(valid, "Preference outside allowed range");
    }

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
                        ScreenResolution desktop) -> UserSettings {
    FrameArray<char> buffer;
    auto const path{paths::join(script_root, "Settings/user-defaults.scm", buffer)};
    auto defaults{read_preferences(sources, script_root, path, desktop)};
    auto& files{sources.files()};
    auto const attributes{files.attributes(personal_file)};
    if (!attributes) {
        require(is_missing(attributes.error()), "Cannot inspect preferences");
        save_user_settings(files, personal_file, defaults, defaults);
    }
    return {defaults, read_preferences(sources, script_root, files.path(personal_file), desktop)};
}

auto save_user_settings(FileManager& files,
                        FileId personal_file,
                        GameSettingsState const& state,
                        GameSettingsState const& defaults) -> void {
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
    StringStorage output;
    auto const path{files.path(personal_file)};
    auto const parent{paths::parent(path)};
    if (!parent.empty()) {
        require(files.create_directories(files.register_path(parent)).has_value(),
                "Cannot create preferences directory");
    }
    require(files
                .write(personal_file,
                       std::format(R"SCM((export preferences)
(import "Libraries/records.scm" copy-with)
(import "Libraries/constructors.scm" screen-resolution)
(import "Settings/user-defaults.scm" (preferences defaults))
(define preferences {})
)SCM",
                                   renderer.render(output, form.build())))
                .has_value(),
            "Cannot save preferences");
}
}
