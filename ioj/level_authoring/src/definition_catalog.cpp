#include <ioj/levels/authoring/definition_catalog.h>

#include "../s7/src/reader_diagnostics.h"
#include <ioj/ascii.h>
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/levels/authoring/campaign_parser.h>
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/level_catalog_category.h>
#include <ioj/paths.h>
#include <ioj/s7/interpreter.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace ioj::levels::authoring {
namespace {
struct EntryState {
    enum class Visit : std::uint8_t { Unvisited, Active, Complete };

    Diagnostics issues{};
    Visit visit{Visit::Unvisited};
};
void add_issue(EntryState& state, DiagnosticCode const code, std::string_view message) {
    if (std::ranges::none_of(state.issues.errors,
                             [code](Diagnostic const& issue) { return issue.code == code; })) {
        state.issues.add(code, "catalog", message);
    }
}
template <typename Definition>
void compact(s7::S7Sources const& sources,
             DefinitionStorage<Definition>& storage,
             std::span<EntryState> states) {
    auto& definitions{storage.definitions};
    std::uint32_t next{};
    auto const count{storage.entries.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto& entry{storage.entries[i]};
        if (!entry.succeeded()) {
            continue;
        }

        auto& diagnostics{states[i].issues};
        if (!diagnostics.errors.empty()) {
            attach_source_path(diagnostics, sources.path(entry.source));
            entry.kind = DefinitionEntryKind::Failure;
            entry.index = storage.diagnostics.size();
            storage.diagnostics.push_back(std::move(diagnostics));
            continue;
        }

        if (entry.index != next) {
            definitions[next] = std::move(definitions[entry.index]);
            entry.index = next;
        }
        ++next;
    }
    definitions.remove_suffix(definitions.size() - next);
}

void validate_levels(s7::S7Sources const& sources, DefinitionStorage<LevelDefinition>& levels) {
    auto const& entries{levels.entries};
    auto const definition{[&](std::uint32_t index) -> LevelDefinition const& {
        return levels.definitions[entries[index].index];
    }};
    FrameArray<EntryState> states;
    states.resize(entries.size());
    std::unordered_map<LevelId, std::uint32_t> indices;
    auto const count{entries.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        if (!entries[index].succeeded()) {
            continue;
        }
        auto const& id{definition(index).metadata().id};
        auto const [found, inserted]{indices.emplace(id, index)};
        if (!inserted) {
            auto const message{std::format("Level id '{}' is declared in '{}' and '{}'",
                                           id.value,
                                           sources.path(entries[found->second].source),
                                           sources.path(entries[index].source))};
            add_issue(states[index], DiagnosticCode::DuplicateLevelId, message);
            add_issue(states[found->second], DiagnosticCode::DuplicateLevelId, message);
        }
    }

    // Explicit frames bound host stack usage even for long catalog dependency chains.
    struct Frame {
        std::uint32_t index{};
        std::size_t next{};
    };
    FrameArray<Frame> stack;
    for (std::uint32_t start{}; start < count; ++start) {
        if (!entries[start].succeeded() || states[start].visit != EntryState::Visit::Unvisited ||
            !states[start].issues.errors.empty()) {
            continue;
        }
        stack.push_back({start});
        states[start].visit = EntryState::Visit::Active;
        while (!stack.empty()) {
            auto& frame{stack.view().back()};
            auto const dependencies{definition(frame.index).unlock_level_ids()};
            if (frame.next == dependencies.size()) {
                states[frame.index].visit = EntryState::Visit::Complete;
                stack.pop_back();
                continue;
            }
            auto const& target{dependencies[frame.next++]};
            auto const found{indices.find(target)};
            if (found == indices.end() || !states[found->second].issues.errors.empty()) {
                add_issue(states[frame.index],
                          DiagnosticCode::UnavailableLevel,
                          std::format("Requires unavailable level '{}'", target.value));
                continue;
            }
            auto const next{found->second};
            if (states[next].visit == EntryState::Visit::Active) {
                auto const cycle{std::ranges::find(stack, next, &Frame::index)};
                std::string cycle_path;
                for (auto position{cycle}; position != stack.end(); ++position) {
                    std::format_to(std::back_inserter(cycle_path),
                                   "{} -> ",
                                   definition(position->index).metadata().id.value);
                }
                cycle_path.append(target.value);
                for (auto position{cycle}; position != stack.end(); ++position) {
                    add_issue(states[position->index],
                              DiagnosticCode::UnlockCycle,
                              std::format("Unlock dependency cycle: {}", cycle_path));
                }
            } else if (states[next].visit == EntryState::Visit::Unvisited) {
                states[next].visit = EntryState::Visit::Active;
                stack.push_back({next});
            }
        }
    }

    bool changed{true};
    while (changed) {
        changed = false;
        for (std::uint32_t index{}; index < count; ++index) {
            if (!entries[index].succeeded() || !states[index].issues.errors.empty()) {
                continue;
            }
            for (auto const& dependency : definition(index).unlock_level_ids()) {
                auto const found{indices.find(dependency)};
                if (found == indices.end() || !states[found->second].issues.errors.empty()) {
                    add_issue(states[index],
                              DiagnosticCode::UnavailableLevel,
                              std::format("Requires unavailable level '{}'", dependency.value));
                    changed = true;
                    break;
                }
            }
        }
    }
    compact(sources, levels, states.view());
}
void validate_campaigns(s7::S7Sources const& sources,
                        DefinitionStorage<CampaignDefinition>& storage,
                        DefinitionStorage<LevelDefinition> const& levels) {
    auto const& campaigns{storage.entries};
    FrameArray<std::string_view> available;
    available.reserve(levels.definitions.size());
    for (auto const& level : levels.definitions) {
        available.push_back(level.metadata().id.value);
    }
    std::ranges::sort(available);
    std::unordered_map<CampaignId, std::uint32_t> indices;
    FrameArray<EntryState> states;
    states.resize(campaigns.size());
    auto const count{campaigns.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        if (!campaigns[index].succeeded()) {
            continue;
        }
        auto const& campaign{storage.definitions[campaigns[index].index]};
        auto const [found, inserted]{indices.emplace(campaign.id, index)};
        if (!inserted) {
            auto const message{
                std::format("Campaign id '{}' is declared more than once", campaign.id.value)};
            add_issue(states[index], DiagnosticCode::DuplicateCampaignId, message);
            add_issue(states[found->second], DiagnosticCode::DuplicateCampaignId, message);
        }
        for (auto const& id : campaign.level_ids) {
            if (!std::ranges::binary_search(available, id.value)) {
                add_issue(states[index],
                          DiagnosticCode::UnavailableLevel,
                          std::format("Campaign references unavailable level '{}'", id.value));
            }
        }
    }
    compact(sources, storage, states.view());
}
}

auto catalog_category(LevelDefinition const& definition) noexcept -> LevelCatalogCategory {
    return definition.player_entity_id().empty() ? LevelCatalogCategory::BattleViewer
                                                 : LevelCatalogCategory::Playable;
}

DefinitionCatalog::DefinitionCatalog(s7::S7Sources const& sources,
                                     DefinitionStorage<LevelDefinition> level_entries,
                                     DefinitionStorage<CampaignDefinition> campaign_entries)
    : levels{std::move(level_entries)}
    , campaigns{std::move(campaign_entries)} {
    validate_levels(sources, levels);
    validate_campaigns(sources, campaigns, levels);
    std::ranges::stable_sort(campaigns.entries, [&](auto const& lhs, auto const& rhs) {
        if (!lhs.succeeded() || !rhs.succeeded()) {
            return lhs.succeeded() && !rhs.succeeded();
        }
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
auto resolution_failure(std::string_view path, FileError error) -> std::unexpected<Diagnostics> {
    Diagnostics diagnostics;
    diagnostics.add(DiagnosticCode::FileOpenFailed,
                    "$",
                    std::format("{} failed (Windows error {})", error.operation, error.code));
    attach_source_path(diagnostics, path);
    return std::unexpected{std::move(diagnostics)};
}

auto relative_entry(std::string_view path) noexcept -> bool {
    if (path.empty() || path.starts_with('/') || path.starts_with('\\') || path.contains(':')) {
        return false;
    }

    for (;;) {
        auto const end{path.find_first_of("/\\")};
        if (path.substr(0, end) == "..") {
            return false;
        }

        if (end == std::string_view::npos) {
            return true;
        }
        path.remove_prefix(end + 1);
    }
}

template <typename Definition, typename Decode>
void read_entry(DefinitionStorage<Definition>& storage,
                s7::S7Sources& sources,
                s7::Interpreter& interpreter,
                std::string_view root,
                s7::ReadResult<std::string> const& path,
                char const* export_name,
                Decode decode) {
    auto source{s7::S7FileIndex::Invalid};
    if (!path) {
        storage.append(source, std::unexpected{detail::diagnostics(path.error())});
        return;
    }

    if (!relative_entry(*path)) {
        Diagnostics diagnostics;
        diagnostics.add(DiagnosticCode::InvalidType,
                        "path",
                        "Definition paths must be relative to the root directory");
        storage.append(source, std::unexpected{std::move(diagnostics)});
        return;
    }

    auto result{interpreter.import_ast(sources, root, *path, export_name, &source)
                    .transform_error(detail::diagnostics)
                    .and_then(decode)};
    FrameArray<char> label;
    storage.append(source,
                   with_source_path(std::move(result),
                                    source == s7::S7FileIndex::Invalid
                                        ? paths::join(root, *path, label)
                                        : sources.path(source)));
}

}

auto read_root_file(s7::S7Sources& sources,
                    std::string_view path,
                    std::optional<std::string_view> script_root) -> CatalogReadResult {
    FrameArray<char> absolute;
    auto const full_path{absolute_path(path, absolute)};
    if (!full_path) {
        return resolution_failure(path, full_path.error());
    }

    auto const root{paths::parent(*full_path)};
    s7::Interpreter interpreter{{.script_library_root_utf8 = script_root.value_or(root)}};
    auto source{s7::S7FileIndex::Invalid};
    auto catalog{
        interpreter.import_ast(sources, root, paths::filename(*full_path), "catalog", &source)
            .and_then([](s7::Ast const& ast) {
                return s7::read<CatalogInput>(ast, ast.root, "catalog");
            })};
    if (!catalog) {
        return with_source_path(ioj::err<CatalogReadResult>(detail::diagnostics(catalog.error())),
                                source == s7::S7FileIndex::Invalid ? *full_path
                                                                   : sources.path(source));
    }
    DefinitionStorage<LevelDefinition> levels;
    DefinitionStorage<CampaignDefinition> campaigns;
    for (auto const& entry : catalog->levels) {
        read_entry(
            levels, sources, interpreter, root, entry, "level-definition", [](s7::Ast const& ast) {
                return parse_level(ast, ast.root);
            });
    }
    for (auto const& entry : catalog->campaigns) {
        read_entry(
            campaigns, sources, interpreter, root, entry, "campaign", [](s7::Ast const& ast) {
                return parse_campaign(ast, ast.root);
            });
    }
    return ioj::ok<CatalogReadResult>(sources, std::move(levels), std::move(campaigns));
}

auto read_script_file(s7::S7Sources& sources,
                      std::string_view path,
                      std::optional<std::string_view> script_root,
                      char const* export_name,
                      s7::ModuleInput* module,
                      s7::S7FileIndex* source) -> std::expected<s7::Ast, Diagnostics> {
    if (module) {
        module->imported = false;
    }
    s7::S7FileIndex local{};
    auto& captured{source ? *source : local};
    captured = s7::S7FileIndex::Invalid;

    FrameArray<char> absolute;
    auto const file{absolute_path(path, absolute)};
    if (!file) {
        return resolution_failure(path, file.error());
    }

    auto const directory{paths::parent(*file)};
    s7::Interpreter interpreter{
        {.script_library_root_utf8 = script_root.value_or(paths::parent(directory)),
         .module_input = module}};
    auto result{
        interpreter.import_ast(sources, directory, paths::filename(*file), export_name, &captured)
            .transform_error(detail::diagnostics)};

    return with_source_path(std::move(result),
                            captured == s7::S7FileIndex::Invalid ? *file : sources.path(captured));
}
}
