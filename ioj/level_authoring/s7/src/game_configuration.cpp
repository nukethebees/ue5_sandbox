#include <ioj/levels/authoring/game_configuration.h>

#include "reader_diagnostics.h"
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/paths.h>
#include <ioj/s7/sources.h>
#include <ioj/s7/writer.h>
#include <ioj/settings/application_settings.h>
#include <ioj/settings/application_settings_reader.h> // IWYU pragma: keep
#include <ioj/settings/entity_definitions_reader.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/game_settings_state_reader.h> // IWYU pragma: keep
#include <ioj/settings/game_settings_state_writer.h>
#include <ioj/settings/screen_resolution.h>

#include <lispb/syntax/sexpr_renderer.h>

#include <expected>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace ioj::levels::authoring {
namespace {
template <class T>
auto read_config(s7::S7Sources& sources,
                 DefinitionReader const& reader,
                 std::filesystem::path const& path,
                 char const* export_name) -> std::expected<T, std::string> {
    using ConfigResult = std::expected<T, std::string>;

    auto ast{reader.read_script_file(sources, path, export_name)};
    if (!ast) {
        return err<ConfigResult>(format_diagnostics(ast.error()));
    }

    auto result{s7::read<T>(s7::Reader{*ast}, ast->root, export_name)};
    if (!result) {
        return err<ConfigResult>(
            std::format("{}: {}",
                        path_to_utf8(path),
                        format_diagnostics(detail::diagnostics(std::move(result.error())))));
    }

    return ok<ConfigResult>(std::move(*result));
}

auto read_preferences(s7::S7Sources& sources,
                      DefinitionReader const& reader,
                      std::filesystem::path const& path,
                      ScreenResolution desktop) {
    auto state{read_config<GameSettingsState>(sources, reader, path, "preferences")};
    if (state) {
        if (state->video.resolution == ScreenResolution{}) {
            state->video.resolution = desktop;
        }
        state->video.overall_quality = graphics_preset(*state);
    }

    return state;
}

}

auto read_entity_definitions(std::filesystem::path const& script_root)
    -> std::expected<settings::EntityDefinitions, std::string> {
    s7::S7Sources sources;
    return read_config<settings::EntityDefinitions>(sources,
                                                    DefinitionReader{script_root},
                                                    paths::entity_definitions(script_root),
                                                    "shared-entity-definitions");
}

auto read_application_settings(s7::S7Sources& sources, std::filesystem::path const& script_root)
    -> ApplicationSettingsResult {
    auto const path{paths::application_settings(script_root)};
    auto settings{read_config<ApplicationSettings>(
        sources, DefinitionReader{script_root}, path, "app-settings")};
    if (settings && settings->observer.speed_step.get() > settings->observer.max_speed.get()) {
        return err<ApplicationSettingsResult>(
            std::format("{}: observer speed-step exceeds max-speed", path_to_utf8(path)));
    }

    return settings;
}

auto read_user_settings(s7::S7Sources& sources,
                        std::filesystem::path const& script_root,
                        std::filesystem::path const& personal_file,
                        ScreenResolution desktop) -> UserSettingsResult {
    DefinitionReader const reader{script_root};
    auto defaults{read_preferences(sources, reader, paths::user_defaults(script_root), desktop)};
    if (!defaults) {
        return err<UserSettingsResult>(std::move(defaults.error()));
    }

    std::error_code error;
    if (!std::filesystem::exists(personal_file, error)) {
        if (error) {
            return err<UserSettingsResult>(
                std::format("{}: {}", path_to_utf8(personal_file), error.message()));
        }

        auto created{save_user_settings(personal_file, *defaults, *defaults)};
        if (!created) {
            return err<UserSettingsResult>(std::move(created.error()));
        }
    }

    auto applied{read_preferences(sources, reader, personal_file, desktop)};
    if (!applied) {
        return err<UserSettingsResult>(std::move(applied.error()));
    }

    return ok<UserSettingsResult>(*defaults, *applied);
}

auto save_user_settings(std::filesystem::path const& personal_file,
                        GameSettingsState const& state,
                        GameSettingsState const& defaults) -> SavePreferencesResult {
    s7::SExprIR ir;
    auto form{ir.form("copy-with", {ir.atom("defaults")})};
    auto const overrides{
        [&](auto const& self, auto& parent, auto const& value, auto const& original) -> void {
            using T = std::remove_cvref_t<decltype(value)>;
            s7::RecordWriter<T>::properties(
                value, &original, [&](std::string_view key, auto const& member, auto const* base) {
                    if (s7::equivalent(member, *base)) {
                        return;
                    }
                    using Field = std::remove_cvref_t<decltype(member)>;
                    auto node{ir.form(std::format(":{}", key))};
                    if constexpr (
                        requires { s7::RecordSchema<Field>::writable; } &&
                        !requires { s7::RecordSchema<Field>::positional; }) {
                        self(self, node, member, *base);
                    } else {
                        node.add(s7::write(ir, member));
                    }
                    parent.add(node.build());
                });
        }};
    overrides(overrides, form, state, defaults);
    lispb::SExprRenderer renderer{ir};
    return write_text_file_atomically(personal_file,
                                      std::format(R"SCM((export preferences)
(import "Libraries/records.scm" copy-with)
(import "Libraries/constructors.scm" resolution)
(import "Settings/user-defaults.scm" (preferences defaults))
(define preferences {})
)SCM",
                                                  renderer.render(form.build())));
}
}
