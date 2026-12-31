#pragma once

#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/levels/authoring/campaign_parser.h>
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/authoring/settings_parser.h>
#include <ioj/paths.h>

#include <gtest/gtest.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <chrono>
#include <format>
#include <optional>
#include <string_view>

namespace ioj::levels::authoring::tests {
inline auto make_test_directory(FileManager& files) -> FileId {
    FrameArray<char> temp;
    auto const root{temporary_directory(temp).value()};
    FrameArray<char> buffer;
    for (;;) {
        auto const path{
            paths::join(root,
                        std::format("level-\u03bb-{}-{}",
                                    GetCurrentProcessId(),
                                    std::chrono::steady_clock::now().time_since_epoch().count()),
                        buffer)};
        auto const id{files.register_path(path)};
        auto created{files.create_directory(id)};
        if (!created && created.error().code == ERROR_ALREADY_EXISTS) {
            continue;
        }
        created.value();
        return id;
    }
}

class ModuleFixture {
  public:
    ModuleFixture(std::string_view name,
                  std::string_view expression,
                  std::string_view imports = {}) {
        FrameArray<char> buffer;
        path_ = files_.register_path(paths::join(files_.path(directory_), "fixture.scm", buffer));
        EXPECT_TRUE(files_.write(
            path_,
            std::format(
                "{}\n(export {})\n(define {} (let ()\n{}\n))\n", imports, name, name, expression)));
    }

    ~ModuleFixture() { EXPECT_TRUE(files_.remove_tree(directory_)); }

    auto path() const noexcept -> std::string_view { return files_.path(path_); }
  private:
    FileManager files_;
    FileId directory_{make_test_directory(files_)};
    FileId path_;
};

inline constexpr std::string_view level_imports{R"(
(import "Libraries/constructors.scm" level entity camera level-completed mine-placement minefield)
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

inline void copy_libraries(FileManager& files, FileId source, std::string_view destination) {
    ASSERT_TRUE(files.create_directory(files.register_path(destination)));
    DirectoryEntries entries;
    ASSERT_TRUE(files.enumerate(source, entries));

    FrameArray<char> buffer;
    auto const count{entries.ids.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const child{entries.ids[i]};
        auto const output{paths::join(destination, paths::filename(files.path(child)), buffer)};
        if (entries.attributes[i].directory()) {
            ASSERT_FALSE(entries.attributes[i].reparse_point());
            copy_libraries(files, child, output);
        } else {
            ASSERT_TRUE(CopyFileA(files.c_str(child), output.data(), TRUE)) << output;
        }
    }
}

inline void copy_script_modules(std::string_view root) {
    FileManager files;
    FrameArray<char> source;
    FrameArray<char> destination;
    auto const libraries{files.register_path(paths::join(IOJ_LEVEL_SCRIPTS, "Libraries", source))};
    copy_libraries(files, libraries, paths::join(root, "Libraries", destination));

    FrameArray<char> settings_buffer;
    auto const settings{paths::join(root, "Settings", settings_buffer)};
    ASSERT_TRUE(files.create_directory(files.register_path(settings)));
    for (auto const file : {"level-defaults.scm",
                            "simulation.scm",
                            "presentation.scm",
                            "entity-geometry.scm",
                            "entity-definitions.scm",
                            "user-defaults.scm",
                            "default-controls.scm"}) {
        auto const from{paths::join(IOJ_LEVEL_SCRIPTS "/Settings", file, source)};
        auto const to{paths::join(settings, file, destination)};
        ASSERT_TRUE(CopyFileA(from.data(), to.data(), TRUE)) << from;
    }
}

class TemporaryLevelDirectory {
  public:
    TemporaryLevelDirectory() { copy_script_modules(path()); }
    ~TemporaryLevelDirectory() { EXPECT_TRUE(files_.remove_tree(root_)); }
    auto files() noexcept -> FileManager& { return files_; }
    auto path() const noexcept -> std::string_view { return files_.path(root_); }
  private:
    FileManager files_;
    FileId root_{make_test_directory(files_)};
};

inline auto load_level(std::optional<std::string_view> script_root,
                       std::string_view path,
                       s7::ModuleInput* module = nullptr) {
    s7::S7Sources sources;
    return read_script_file(sources, path, script_root, "level-definition", module)
        .and_then(
            [&](s7::Ast const& ast) { return with_source_path(parse_level(ast, ast.root), path); });
}
inline auto load_settings(std::string_view path = IOJ_LEVEL_SCRIPTS
                          "/Settings/level-defaults.scm") {
    s7::S7Sources sources;
    return read_script_file(sources, path, IOJ_LEVEL_SCRIPTS, "game-settings")
        .and_then([&](s7::Ast const& ast) {
            return with_source_path(parse_settings(ast, ast.root), path);
        });
}
inline auto read_test_level(std::string_view source, std::string_view imports = {}) {
    return load_level(
        IOJ_LEVEL_SCRIPTS,
        ModuleFixture{"level-definition", source, std::format("{}\n{}", level_imports, imports)}
            .path());
}
inline auto read_test_settings(std::string_view source) {
    return load_settings(ModuleFixture{"game-settings", source, settings_imports}.path());
}
inline auto read_test_value(std::string_view source) {
    s7::S7Sources sources;
    return read_script_file(
        sources,
        ModuleFixture{
            "value",
            source,
            std::format("{}\n(import \"Libraries/constructors.scm\" catalog screen-resolution)",
                        level_imports)}
            .path(),
        IOJ_LEVEL_SCRIPTS,
        "value");
}
inline auto read_test_campaign(std::string_view source) -> CampaignDefinitionReadResult {
    s7::S7Sources sources;
    return read_script_file(
               sources,
               ModuleFixture{"value", source, R"((import "Libraries/constructors.scm" campaign))"}
                   .path(),
               IOJ_LEVEL_SCRIPTS,
               "value")
        .and_then([](s7::Ast const& ast) { return parse_campaign(ast, ast.root); });
}
}
