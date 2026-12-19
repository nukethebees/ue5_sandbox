#pragma once

#include <ioj/levels/authoring/campaign_parser.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/authoring/settings_parser.h>

#include <chrono>
#include <format>
#include <fstream>

namespace ioj::levels::authoring::tests {
class ModuleFixture {
  public:
    ModuleFixture(std::string_view name,
                  std::string_view expression,
                  std::string_view imports = {}) {
        auto const temp{std::filesystem::temp_directory_path()};
        do {
            directory_ =
                temp / std::format("ioj-module-{}",
                                   std::chrono::steady_clock::now().time_since_epoch().count());
        } while (!std::filesystem::create_directory(directory_));
        path_ = directory_ / "fixture.scm";
        std::ofstream file{path_, std::ios::binary};
        file.exceptions(std::ios::badbit | std::ios::failbit);
        file << imports << "\n"
             << std::format("(export {})\n(define {} (let ()\n{}\n))\n", name, name, expression);
    }
    ~ModuleFixture() {
        std::error_code ignored;
        std::filesystem::remove_all(directory_, ignored);
    }
    auto path() const -> std::filesystem::path const& { return path_; }
  private:
    std::filesystem::path directory_;
    std::filesystem::path path_;
};

inline constexpr std::string_view level_imports{R"(
(import "Libraries/constructors.scm" level entity camera level-completed mine-placement minefield world-aabb)
(import "Libraries/records.scm" copy-with record-ref record-set!)
(import "Libraries/logic.scm" logic on initially timer timer-elapsed start-timer stop win change-points
  all-of any-of not-of xor-of entity-destroyed entity-kills-reached entity-reached-position
  latch latched-true latched-false spawn-group spawn)
(import "Settings/level-defaults.scm" game-settings)
)"};
inline constexpr std::string_view settings_imports{R"(
(import "Libraries/records.scm" copy-with record-ref)
(import "Libraries/constructors.scm" fighter-launch-point twinkle-settings)
(import "Settings/level-defaults.scm" (game-settings base))
)"};

inline void copy_script_modules(std::filesystem::path const& root) {
    std::filesystem::path const scripts{IOJ_LEVEL_SCRIPTS};
    std::filesystem::create_directories(root / "Settings");
    std::filesystem::copy(
        scripts / "Libraries", root / "Libraries", std::filesystem::copy_options::recursive);
    for (auto const file : {"level-defaults.scm",
                            "simulation.scm",
                            "presentation.scm",
                            "entity-geometry.scm",
                            "entity-definitions.scm",
                            "user-defaults.scm",
                            "default-controls.scm"}) {
        std::filesystem::copy_file(scripts / "Settings" / file, root / "Settings" / file);
    }
}

inline auto load_level(DefinitionReader const& reader,
                       std::filesystem::path const& path,
                       s7::ModuleInput* module = nullptr) {
    s7::S7Sources sources;
    return reader.read_script_file(sources, path, "level-definition", module)
        .and_then(
            [&](s7::Ast const& ast) { return with_source_path(parse_level(ast, ast.root), path); });
}
inline auto
    load_settings(std::filesystem::path const& path = std::filesystem::path{IOJ_LEVEL_SCRIPTS} /
                                                      "Settings/level-defaults.scm") {
    s7::S7Sources sources;
    return DefinitionReader{IOJ_LEVEL_SCRIPTS}
        .read_script_file(sources, path, "game-settings")
        .and_then([&](s7::Ast const& ast) {
            return with_source_path(parse_settings(ast, ast.root), path);
        });
}
inline auto read_test_level(std::string_view source, std::string_view imports = {}) {
    return load_level(
        DefinitionReader{IOJ_LEVEL_SCRIPTS},
        ModuleFixture{"level-definition", source, std::format("{}\n{}", level_imports, imports)}
            .path());
}
inline auto read_test_settings(std::string_view source) {
    return load_settings(ModuleFixture{"game-settings", source, settings_imports}.path());
}
inline auto read_test_value(std::string_view source) {
    s7::S7Sources sources;
    return DefinitionReader{IOJ_LEVEL_SCRIPTS}.read_script_file(
        sources,
        ModuleFixture{
            "value",
            source,
            std::format("{}\n(import \"Libraries/constructors.scm\" catalog screen-resolution)",
                        level_imports)}
            .path(),
        "value");
}
inline auto read_test_campaign(std::string_view source) -> CampaignDefinitionReadResult {
    s7::S7Sources sources;
    return DefinitionReader{IOJ_LEVEL_SCRIPTS}
        .read_script_file(
            sources,
            ModuleFixture{"value", source, R"((import "Libraries/constructors.scm" campaign))"}
                .path(),
            "value")
        .and_then([](s7::Ast const& ast) { return parse_campaign(ast, ast.root); });
}
}
