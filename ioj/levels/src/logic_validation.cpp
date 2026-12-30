#include <ioj/levels/logic_validation.h>

#include <ioj/frame_array.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace ioj::levels {
void validate_logic(LogicDefinition const& logic,
                    std::span<EntitySpawnDefinition const> entities,
                    Diagnostics& diagnostics) {
    auto const initial_count{diagnostics.errors.size()};
    auto error{[&](std::string_view path, std::string_view message) {
        diagnostics.add(DiagnosticCode::InvalidLogicStructure, path, message);
    }};
    auto entity{[&](EntityId const& id) {
        return std::ranges::find(entities, id, &EntitySpawnDefinition::id);
    }};
    auto require_entity{[&](EntityId const& id, std::string const& path) {
        if (entity(id) == entities.end()) {
            error(path, std::format("Unknown entity: {}", id.value));
        }
    }};
    auto const count{logic.expressions.size()};
    if (!std::in_range<ExprIndex>(count)) {
        error("level.logic.expressions", "Too many expressions for the expression index");
        return;
    }
    auto require_expression{[&](ExprIndex index, std::string const& path) {
        if (index >= count) {
            error(path, std::format("Invalid expression reference: {}", index));
        }
    }};
    auto const& payloads{logic.payloads};
    auto effects{[&](std::span<EffectRef const> values, std::string_view parent) {
        auto const effect_count{values.size()};
        for (std::size_t i{}; i < effect_count; ++i) {
            auto const path{std::format("{}[{}]", parent, i)};
            auto const ref{values[i]};
            if (!payloads.contains(ref)) {
                error(path, "Invalid effect payload reference");
                continue;
            }

            auto const row{ref.index()};
            switch (ref.kind()) {
                case EffectKind::Spawn:
                    if (payloads.spawns[row].group >= logic.spawn_groups.size()) {
                        error(path + ".group", "Invalid spawn group reference");
                    }
                    break;
                case EffectKind::StartTimer:
                    if (payloads.timer_starts[row].timer >= logic.timer_count) {
                        error(path + ".timer", "Invalid timer reference");
                    }
                    break;
                case EffectKind::Win:
                case EffectKind::ChangePoints: {
                    auto const team{ref.kind() == EffectKind::Win
                                        ? payloads.wins[row].team
                                        : payloads.points_changes[row].team};
                    if (!std::ranges::contains(EnumTraits<Team>::values, team)) {
                        error(path + ".team", "Invalid team");
                    }
                    break;
                }
                case EffectKind::Stop:
                    break;
            }
        }
    }};
    effects(logic.initial_effects, "level.logic.initial-effects");
    auto const rule_count{logic.rules.size()};
    for (std::size_t i{}; i < rule_count; ++i) {
        auto const& rule{logic.rules[i]};
        auto const path{std::format("level.logic.rules[{}]", i)};
        require_expression(rule.when, path + ".when");
        effects(rule.effects, path + ".effects");
    }

    auto const latch_count{logic.latches.size()};
    for (std::size_t i{}; i < latch_count; ++i) {
        auto const& latch{logic.latches[i]};
        auto const path{std::format("level.logic.latches[{}]", i)};
        require_expression(latch.when, path + ".when");
        require_expression(latch.value, path + ".value");
    }

    std::unordered_set<EntityId> grouped;
    auto const group_count{logic.spawn_groups.size()};
    for (std::size_t i{}; i < group_count; ++i) {
        auto const& group{logic.spawn_groups[i]};
        auto const path{std::format("level.logic.spawn-groups[{}]", i)};
        if (group.name.empty() || std::ranges::contains(std::span{logic.spawn_groups}.first(i),
                                                        group.name,
                                                        &SpawnGroupDefinition::name)) {
            error(path + ".name", "Spawn group names must be nonempty and unique");
        }
        if (group.entities.empty()) {
            error(path + ".entities", "Spawn group must contain entities");
        }
        auto const entity_count{group.entities.size()};
        for (std::size_t j{}; j < entity_count; ++j) {
            auto const& id{group.entities[j]};
            auto const location{std::format("{}.entities[{}]", path, j)};
            require_entity(id, location);
            if (!grouped.insert(id).second) {
                error(location,
                      std::format("Entity belongs to more than one spawn group: {}", id.value));
            }
            auto const found{entity(id)};
            if (found != entities.end() && (found->archetype == EntityArchetype::PlayerFighter ||
                                            found->spawn_time_seconds != 0.0)) {
                error(location,
                      "Explicit spawn groups cannot contain the player or scheduled entities");
            }
        }
    }
    for (std::size_t i{}; i < count; ++i) {
        auto const expression{logic.expressions[i]};
        auto const path{std::format("level.logic.expressions[{}]", i)};
        if (!payloads.contains(expression)) {
            error(path, "Invalid expression payload reference");
            continue;
        }
        auto const children{payloads.children(expression)};
        auto const child_count{children.size()};
        for (std::size_t j{}; j < child_count; ++j) {
            require_expression(children[j], std::format("{}.children[{}]", path, j));
        }
        if (expression.kind() == ExprKind::Not && child_count != 1) {
            error(path + ".children", "not-of requires one expression");
        }
        auto const row{expression.index()};
        switch (expression.kind()) {
            case ExprKind::EntityDestroyed:
                require_entity(payloads.destroyed[row].entity, path + ".entity");
                break;
            case ExprKind::EntityReachedPosition:
                require_entity(payloads.reached_position[row].entity, path + ".entity");
                break;
            case ExprKind::EntityKillsReached: {
                auto const& value{payloads.kills_reached[row]};
                auto const source_count{value.entities.size()};
                for (std::size_t j{}; j < source_count; ++j) {
                    auto const& id{value.entities[j]};
                    auto const location{std::format("{}.entities[{}]", path, j)};
                    require_entity(id, location);
                    if (std::ranges::contains(std::span{value.entities}.first(j), id)) {
                        error(location, std::format("Kill sources must be distinct: {}", id.value));
                    }
                }
                break;
            }
            case ExprKind::TimerElapsed:
                if (payloads.elapsed[row].timer >= logic.timer_count) {
                    error(path + ".timer", "Invalid timer observation");
                }
                break;
            case ExprKind::LatchedTrue:
            case ExprKind::LatchedFalse:
                if (payloads.latch_index(expression) >= logic.latches.size()) {
                    error(path + ".latch", "Invalid latch observation");
                }
                break;
            default:
                break;
        }
    }
    if (diagnostics.errors.size() != initial_count) {
        return;
    }
    struct Visit {
        ExprIndex node;
        std::size_t next{};
    };
    FrameArray<std::uint8_t> states;
    states.set_num(static_cast<ExprIndex>(count));
    FrameArray<Visit> stack;
    for (ExprIndex index{}; index < count; ++index) {
        if (states[index]) {
            continue;
        }
        states[index] = 1;
        stack.add({index});
        while (!stack.is_empty()) {
            auto& visit{stack.view().back()};
            auto const expression{logic.expressions[visit.node]};
            auto children{payloads.children(expression)};
            std::array<ExprIndex, 2> latch_inputs{};
            if (expression.kind() == ExprKind::LatchedTrue ||
                expression.kind() == ExprKind::LatchedFalse) {
                auto const& latch{logic.latches[payloads.latch_index(expression)]};
                latch_inputs = {latch.when, latch.value};
                children = latch_inputs;
            }
            if (visit.next == children.size()) {
                states[visit.node] = 2;
                stack.set_num(stack.num() - 1);
                continue;
            }
            auto const child{children[visit.next++]};
            if (states[child] == 1) {
                error(
                    std::format("level.logic.expressions[{}]", visit.node),
                    std::format("Logic cycle to expressions[{}]: combinational cycles and authored "
                                "latch feedback are not supported",
                                child));
                return;
            }
            if (!states[child]) {
                states[child] = 1;
                stack.add({child});
            }
        }
    }
}
}
