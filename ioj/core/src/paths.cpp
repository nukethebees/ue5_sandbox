#include <ioj/paths.h>

#include <format>
#include <string>

namespace ioj::paths {
auto project_file(std::filesystem::path const& project_directory) -> std::filesystem::path {
    return project_directory / "Sandbox.uproject";
}

auto staged_player_marker(std::filesystem::path const& saved_directory) -> std::filesystem::path {
    return saved_directory / "IojPlayer.path";
}

auto level_scripts(std::filesystem::path const& project_directory) -> std::filesystem::path {
    return project_directory / "LevelScripts";
}

auto level_script(std::filesystem::path const& script_root, std::filesystem::path const& level_name)
    -> std::filesystem::path {
    auto file{script_root / level_name / level_name};
    file += ".scm";
    return file;
}

auto ui_icon(std::filesystem::path const& plugin_directory, std::filesystem::path const& icon_name)
    -> std::filesystem::path {
    auto file{plugin_directory / "Resources/UI/Hive" / icon_name};
    file += ".svg";
    return file;
}

auto catalog(std::filesystem::path const& script_root) -> std::filesystem::path {
    return script_root / "catalog.scm";
}

auto entity_definitions(std::filesystem::path const& script_root) -> std::filesystem::path {
    return script_root / "Settings/entity-definitions.scm";
}

auto entity_geometry(std::filesystem::path const& script_root) -> std::filesystem::path {
    return script_root / "Settings/entity-geometry.scm";
}

auto level_defaults(std::filesystem::path const& script_root) -> std::filesystem::path {
    return script_root / "Settings/level-defaults.scm";
}

auto user_defaults(std::filesystem::path const& script_root) -> std::filesystem::path {
    return script_root / "Settings/user-defaults.scm";
}

auto application_settings(std::filesystem::path const& script_root) -> std::filesystem::path {
    return script_root / "Settings/application.scm";
}

auto editor_config(std::filesystem::path const& level_directory) -> std::filesystem::path {
    return level_directory / "editor-config.scm";
}

auto window_position(std::filesystem::path const& preferences_directory) -> std::filesystem::path {
    return preferences_directory / "window-position.txt";
}

auto profile_selection(std::filesystem::path const& save_directory) -> std::filesystem::path {
    return save_directory / "selection.bsave";
}

auto personal_preferences(std::filesystem::path const& user_directory,
                          std::filesystem::path const& editor_scripts_directory,
                          std::filesystem::path const& local_data) -> std::filesystem::path {
    if (!user_directory.empty()) {
        return user_directory / "Config/preferences.scm";
    }

    if (!editor_scripts_directory.empty()) {
        return editor_scripts_directory / "Settings/preferences.scm";
    }

    return local_data / "IsleOfJebbers/Config/preferences.scm";
}

auto profile_saves(std::filesystem::path const& project_directory,
                   std::filesystem::path const& user_directory,
                   std::filesystem::path const& local_data,
                   bool shipping_build) -> std::filesystem::path {
    auto user_root{user_directory};
    if (user_root.empty()) {
        auto const installed{shipping_build || std::filesystem::is_regular_file(
                                                   project_directory.parent_path() /
                                                   "Engine/Build/InstalledProjectBuild.txt")};
        user_root = installed ? local_data / "Sandbox" : project_directory;
    }
    return user_root / "Saved/SaveGames";
}

auto profile(std::filesystem::path const& save_directory, std::string_view id)
    -> std::filesystem::path {
    auto const filename{std::format("{}.bsave", id)};
    return save_directory / std::filesystem::path{std::u8string{filename.begin(), filename.end()}};
}

auto profile_backup(std::filesystem::path save_file) -> std::filesystem::path {
    save_file += ".bak";
    return save_file;
}
}
