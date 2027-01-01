#include <ioj/levels/authoring/definition_catalog.h>

#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/level_catalog_category.h>
#include <ioj/paths.h>
#include <ioj/require.h>
#include <ioj/s7/interpreter.h>
#include <ioj/strings.h>

#include <cstdint>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace ioj::levels::authoring {
namespace {
enum class Visit : std::uint8_t { Unvisited, Active, Complete };
void validate_catalog(DefinitionStorage<LevelDefinition> const& levels) {
    auto const& definitions{levels.definitions};
    FrameArray<Visit> states;
    states.resize(definitions.size());
    std::unordered_map<LevelId, std::uint32_t> indices;
    auto const count{definitions.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        require(indices.emplace(definitions[index].id(), index).second, "Duplicate level id");
    }
    // Explicit frames bound host stack usage even for long catalog dependency chains.
    struct Frame {
        std::uint32_t index{};
        std::size_t next{};
    };
    FrameArray<Frame> stack;
    for (std::uint32_t start{}; start < count; ++start) {
        if (states[start] != Visit::Unvisited) {
            continue;
        }
        stack.push_back({start});
        states[start] = Visit::Active;
        while (!stack.empty()) {
            auto& frame{stack.view().back()};
            auto const dependencies{definitions[frame.index].unlock_level_ids()};
            if (frame.next == dependencies.size()) {
                states[frame.index] = Visit::Complete;
                stack.pop_back();
                continue;
            }
            auto const& target{dependencies[frame.next++]};
            auto const found{indices.find(target)};
            require(found != indices.end(), "Unavailable unlock level");
            auto const next{found->second};
            require(states[next] != Visit::Active, "Unlock dependency cycle");
            if (states[next] == Visit::Unvisited) {
                states[next] = Visit::Active;
                stack.push_back({next});
            }
        }
    }
}
}

auto catalog_category(LevelDefinition const& definition) noexcept -> LevelCatalogCategory {
    return definition.player_entity_id().empty() ? LevelCatalogCategory::BattleViewer
                                                 : LevelCatalogCategory::Playable;
}

DefinitionCatalog::DefinitionCatalog(DefinitionStorage<LevelDefinition> level_entries)
    : levels{std::move(level_entries)} {
    validate_catalog(levels);
}

auto read_root_file(s7::S7Sources& sources,
                    std::string_view path,
                    Strings& strings,
                    std::optional<std::string_view> script_root) -> DefinitionCatalog {
    FrameArray<char> absolute;
    auto const full_path{absolute_path(path, absolute)};
    require(full_path.has_value(), "Invalid catalog path");

    auto const root{paths::parent(*full_path)};
    s7::Interpreter interpreter{{.script_library_root_utf8 = script_root.value_or(root)}};
    auto ast{interpreter.import_ast(sources, root, paths::filename(*full_path), "catalog")};
    auto catalog{s7::read<CatalogInput>(ast, ast.root)};
    DefinitionStorage<LevelDefinition> levels;
    for (auto const& entry : catalog.levels) {
        auto source{s7::S7FileIndex::Invalid};
        auto level_ast{interpreter.import_ast(sources, root, entry, "level-definition", &source)};
        levels.append(source, parse_level(level_ast, level_ast.root, strings));
    }
    return DefinitionCatalog{std::move(levels)};
}

auto read_script_file(s7::S7Sources& sources,
                      std::string_view path,
                      std::optional<std::string_view> script_root,
                      char const* export_name,
                      s7::ModuleInput* module,
                      s7::S7FileIndex* source) -> s7::Ast {
    if (module) {
        module->imported = false;
    }
    FrameArray<char> absolute;
    auto const file{absolute_path(path, absolute)};
    require(file.has_value(), "Invalid script path");
    auto const directory{paths::parent(*file)};
    s7::Interpreter interpreter{
        {.script_library_root_utf8 = script_root.value_or(paths::parent(directory)),
         .module_input = module}};
    return interpreter.import_ast(sources, directory, paths::filename(*file), export_name, source);
}
}
