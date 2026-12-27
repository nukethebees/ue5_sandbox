#include <ioj/paths.h>

#include <format>
#include <string>

namespace ioj::paths {
auto level_scripts(std::filesystem::path const& project_directory) -> std::filesystem::path {
    return project_directory / "LevelScripts";
}

auto level_script(std::filesystem::path const& script_root, std::filesystem::path const& level_name)
    -> std::filesystem::path {
    auto file{script_root / level_name / level_name};
    file += ".scm";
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

auto profile_selection(std::filesystem::path const& save_directory) -> std::filesystem::path {
    return save_directory / "selection.bsave";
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
