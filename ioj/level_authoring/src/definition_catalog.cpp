#include <ioj/levels/authoring/definition_catalog.h>

#include <ioj/ascii.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/levels/authoring/campaign_parser.h>
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/level_catalog_category.h>
#include <ioj/paths.h>
#include <ioj/require.h>
#include <ioj/s7/interpreter.h>

#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace ioj::levels::authoring {
namespace {
enum class Visit : std::uint8_t { Unvisited, Active, Complete };
void validate_catalog(DefinitionStorage<LevelDefinition> const& levels,
                      DefinitionStorage<CampaignDefinition> const& campaigns) {
    auto const& definitions{levels.definitions};
    FrameArray<Visit> states;
    states.resize(definitions.size());
    std::unordered_map<LevelId, std::uint32_t> indices;
    auto const count{definitions.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        require(indices.emplace(definitions[index].metadata().id, index).second,
                "Duplicate level id");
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

    std::unordered_set<CampaignId> ids;
    for (auto const& campaign : campaigns.definitions) {
        require(ids.insert(campaign.id).second, "Duplicate campaign id");
        for (auto const& id : campaign.level_ids) {
            require(indices.contains(id), "Unavailable campaign level");
        }
    }
}
}

auto catalog_category(LevelDefinition const& definition) noexcept -> LevelCatalogCategory {
    return definition.player_entity_id().empty() ? LevelCatalogCategory::BattleViewer
                                                 : LevelCatalogCategory::Playable;
}

DefinitionCatalog::DefinitionCatalog(DefinitionStorage<LevelDefinition> level_entries,
                                     DefinitionStorage<CampaignDefinition> campaign_entries)
    : levels{std::move(level_entries)}
    , campaigns{std::move(campaign_entries)} {
    validate_catalog(levels, campaigns);
    std::ranges::stable_sort(campaigns.entries, [&](auto const& lhs, auto const& rhs) {
        auto const& left{campaigns.definitions[lhs.index]};
        auto const& right{campaigns.definitions[rhs.index]};
        if (equals_ignore_case(left.title, right.title)) {
            return left.id.value < right.id.value;
        }
        return std::ranges::lexicographical_compare(
            left.title, right.title, std::ranges::less{}, ioj::tolower, ioj::tolower);
    });
}

namespace {
template <typename Definition, typename Decode>
void read_entry(DefinitionStorage<Definition>& storage,
                s7::S7Sources& sources,
                s7::Interpreter& interpreter,
                std::string_view root,
                std::string_view path,
                char const* export_name,
                Decode decode) {
    auto source{s7::S7FileIndex::Invalid};
    auto ast{interpreter.import_ast(sources, root, path, export_name, &source)};
    storage.append(source, decode(ast));
}

}

auto read_root_file(s7::S7Sources& sources,
                    std::string_view path,
                    std::optional<std::string_view> script_root) -> DefinitionCatalog {
    FrameArray<char> absolute;
    auto const full_path{absolute_path(path, absolute)};
    require(full_path.has_value(), "Invalid catalog path");

    auto const root{paths::parent(*full_path)};
    s7::Interpreter interpreter{{.script_library_root_utf8 = script_root.value_or(root)}};
    auto ast{interpreter.import_ast(sources, root, paths::filename(*full_path), "catalog")};
    auto catalog{s7::read<CatalogInput>(ast, ast.root)};
    DefinitionStorage<LevelDefinition> levels;
    DefinitionStorage<CampaignDefinition> campaigns;
    for (auto const& entry : catalog.levels) {
        read_entry(
            levels, sources, interpreter, root, entry, "level-definition", [](s7::Ast const& ast) {
                return parse_level(ast, ast.root);
            });
    }
    for (auto const& entry : catalog.campaigns) {
        read_entry(
            campaigns, sources, interpreter, root, entry, "campaign", [](s7::Ast const& ast) {
                return parse_campaign(ast, ast.root);
            });
    }
    return {std::move(levels), std::move(campaigns)};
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
