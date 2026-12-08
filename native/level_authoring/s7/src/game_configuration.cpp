#include <ioj/levels/authoring/game_configuration.h>

#include "reader_diagnostics.h"
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/diagnostics.h>
#include <ioj/s7/writer.h>
#include <ioj/settings/application_settings.h>
#include <ioj/settings/application_settings_reader.h> // IWYU pragma: keep
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/game_settings_state_reader.h> // IWYU pragma: keep
#include <ioj/settings/game_settings_state_writer.h>
#include <ioj/settings/screen_resolution.h>

#include <codegen/sexpr/sexpr_renderer.h>

#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace ioj::levels::authoring {
namespace {
template <class T>
auto read_config(DefinitionReader const& reader,
                 std::filesystem::path const& path,
                 char const* export_name) -> std::expected<T, std::string> {
    using ConfigResult = std::expected<T, std::string>;

    auto ast{reader.read_script_file(path, export_name)};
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

auto read_preferences(DefinitionReader const& reader,
                      std::filesystem::path const& path,
                      ScreenResolution desktop) {
    auto state{read_config<GameSettingsState>(reader, path, "preferences")};
    if (state) {
        if (state->video.resolution == ScreenResolution{}) {
            state->video.resolution = desktop;
        }
        state->video.overall_quality = graphics_preset(*state);
    }

    return state;
}

auto write_preferences(std::filesystem::path const& path, std::string_view source)
    -> SavePreferencesResult {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return err<SavePreferencesResult>(
            std::format("{}: {}", path_to_utf8(path), error.message()));
    }

    auto temporary{path};
    temporary += std::format(".{:x}.tmp", std::random_device{}());
    std::ofstream output{temporary, std::ios::binary | std::ios::noreplace};
    if (!output) {
        return err<SavePreferencesResult>(std::format("Cannot create {}", path_to_utf8(temporary)));
    }

    output << source;
    output.close();
    if (output) {
        std::filesystem::rename(temporary, path, error);
    }

    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    if (!output || error) {
        return err<SavePreferencesResult>(std::format(
            "Cannot save {}: {}", path_to_utf8(path), error ? error.message() : "write failed"));
    }

    return {};
}
}

auto read_application_settings(std::filesystem::path const& script_root)
    -> ApplicationSettingsResult {
    auto const path{script_root / "Settings/application.scm"};
    auto settings{
        read_config<ApplicationSettings>(DefinitionReader{script_root}, path, "app-settings")};
    if (settings && settings->observer.speed_step.get() > settings->observer.max_speed.get()) {
        return err<ApplicationSettingsResult>(
            std::format("{}: observer speed-step exceeds max-speed", path_to_utf8(path)));
    }

    return settings;
}

auto read_user_settings(std::filesystem::path const& script_root,
                        std::filesystem::path const& personal_file,
                        ScreenResolution desktop) -> UserSettingsResult {
    DefinitionReader const reader{script_root};
    auto defaults{read_preferences(reader, script_root / "Settings/user-defaults.scm", desktop)};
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

    auto applied{read_preferences(reader, personal_file, desktop)};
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
    auto write_category{[&]<typename T>(std::string_view key, T const& category, T const* base) {
        if (s7::equivalent(category, *base)) {
            return;
        }

        auto const category_key{ir.atom(std::format(":{}", key))};
        auto const inherited{
            ir.form("user-settings-ref", {ir.atom("defaults"), category_key}).build()};
        auto overrides{ir.form("copy-with", {inherited})};
        s7::TypeWriter<T>::properties(category, base, s7::PropertyWriter{ir, overrides});
        form.field(key, overrides.build());
    }};
    s7::TypeWriter<GameSettingsState>::properties(state, &defaults, write_category);
    lispb::codegen::sexpr::SExprRenderer renderer{ir};
    return write_preferences(
        personal_file,
        std::format("(export preferences)\n(define defaults (module-ref (import-module "
                    "\"Settings/user-defaults.scm\") 'preferences))\n(define preferences {})\n",
                    renderer.render(form.build())));
}
}
