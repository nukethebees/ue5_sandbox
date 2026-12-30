#include <ioj/levels/authoring/definition_catalog.h>

#include <ioj/ascii.h>
#include <ioj/frame_array.h>
#include <ioj/levels/level_catalog_category.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <span>
#include <string_view>
#include <unordered_map>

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
    states.set_num(entries.size());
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
        stack.add({start});
        states[start].visit = EntryState::Visit::Active;
        while (!stack.is_empty()) {
            auto& frame{stack.view().back()};
            auto const dependencies{definition(frame.index).unlock_level_ids()};
            if (frame.next == dependencies.size()) {
                states[frame.index].visit = EntryState::Visit::Complete;
                stack.set_num(stack.num() - 1);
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
                stack.add({next});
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
        available.add(level.metadata().id.value);
    }
    std::ranges::sort(available);
    std::unordered_map<CampaignId, std::uint32_t> indices;
    FrameArray<EntryState> states;
    states.set_num(campaigns.size());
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
}
