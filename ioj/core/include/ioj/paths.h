#pragma once

#include <filesystem>
#include <string_view>

namespace ioj::paths {
[[nodiscard]] auto project_file(std::filesystem::path const& project_directory)
    -> std::filesystem::path;
[[nodiscard]] auto staged_player_marker(std::filesystem::path const& saved_directory)
    -> std::filesystem::path;
[[nodiscard]] auto level_scripts(std::filesystem::path const& project_directory)
    -> std::filesystem::path;
[[nodiscard]] auto level_script(std::filesystem::path const& script_root,
                                std::filesystem::path const& level_name) -> std::filesystem::path;
[[nodiscard]] auto ui_icon(std::filesystem::path const& plugin_directory,
                           std::filesystem::path const& icon_name) -> std::filesystem::path;
[[nodiscard]] auto catalog(std::filesystem::path const& script_root) -> std::filesystem::path;
[[nodiscard]] auto entity_definitions(std::filesystem::path const& script_root)
    -> std::filesystem::path;
[[nodiscard]] auto entity_geometry(std::filesystem::path const& script_root)
    -> std::filesystem::path;
[[nodiscard]] auto level_defaults(std::filesystem::path const& script_root)
    -> std::filesystem::path;
[[nodiscard]] auto user_defaults(std::filesystem::path const& script_root) -> std::filesystem::path;
[[nodiscard]] auto application_settings(std::filesystem::path const& script_root)
    -> std::filesystem::path;
[[nodiscard]] auto editor_config(std::filesystem::path const& level_directory)
    -> std::filesystem::path;
[[nodiscard]] auto window_position(std::filesystem::path const& preferences_directory)
    -> std::filesystem::path;
[[nodiscard]] auto profile_selection(std::filesystem::path const& save_directory)
    -> std::filesystem::path;
[[nodiscard]] auto personal_preferences(std::filesystem::path const& user_directory,
                                        std::filesystem::path const& editor_scripts_directory,
                                        std::filesystem::path const& local_data)
    -> std::filesystem::path;
[[nodiscard]] auto profile_saves(std::filesystem::path const& project_directory,
                                 std::filesystem::path const& user_directory,
                                 std::filesystem::path const& local_data,
                                 bool shipping_build) -> std::filesystem::path;
[[nodiscard]] auto profile(std::filesystem::path const& save_directory, std::string_view id)
    -> std::filesystem::path;
[[nodiscard]] auto profile_backup(std::filesystem::path save_file) -> std::filesystem::path;
}
