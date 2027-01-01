#include <ioj/levels/logic_validation.h>

#include <ioj/frame_array.h>
#include <ioj/linear_set.h>
#include <ioj/require.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace ioj::levels {
void validate_logic(LogicDefinition const& logic, std::span<EntitySpawnDefinition const> entities) {
    auto entity{[&](EntityId const& id) {
        require(!id.empty(), "Unknown entity");
        return std::ranges::find(entities, id, &EntitySpawnDefinition::id);
    }};
    auto require_entity{
        [&](EntityId const& id) { require(entity(id) != entities.end(), "Unknown entity"); }};
    auto const count{logic.expressions.size()};
    auto require_expression{
        [&](ExprIndex index) { require(index < count, "Invalid expression reference"); }};
    auto const& payloads{logic.payloads};
    auto effects{[&](std::span<EffectRef const> values) {
        auto const effect_count{values.size()};
        for (std::size_t i{}; i < effect_count; ++i) {
            auto const ref{values[i]};
            require(payloads.contains(ref), "Invalid effect payload reference");

            auto const row{ref.index()};
            switch (ref.kind()) {
                case EffectKind::Spawn:
                    require(payloads.spawns[row].group < logic.spawn_groups.size(),
                            "Invalid spawn group reference");
                    break;
                case EffectKind::StartTimer:
                    require(payloads.timer_starts[row].timer < logic.timer_count,
                            "Invalid timer reference");
                    break;
                case EffectKind::Win:
                case EffectKind::ChangePoints: {
                    auto const team{ref.kind() == EffectKind::Win
                                        ? payloads.wins[row].team
                                        : payloads.points_changes[row].team};
                    require(std::ranges::contains(EnumTraits<Team>::values, team), "Invalid team");
                    break;
                }
                case EffectKind::Stop:
                    break;
            }
        }
    }};
    effects(logic.initial_effects);
    auto const rule_count{logic.rules.size()};
    for (std::uint32_t i{}; i < rule_count; ++i) {
        auto const& rule{logic.rules[i]};
        require_expression(rule.when);
        effects(rule.effects);
    }

    auto const latch_count{logic.latches.size()};
    for (LatchIndex i{}; i < latch_count; ++i) {
        auto const& latch{logic.latches[i]};
        require_expression(latch.when);
        require_expression(latch.value);
    }

    std::size_t grouped_count{};
    for (auto const& group : logic.spawn_groups) {
        grouped_count += group.entities.size();
    }
    LinearSet<EntityId> grouped;
    grouped.reserve(grouped_count);
    auto const group_count{logic.spawn_groups.size()};
    for (SpawnGroupIndex i{}; i < group_count; ++i) {
        auto const& group{logic.spawn_groups[i]};
        require(!group.name.empty() &&
                    !std::ranges::contains(std::span{logic.spawn_groups}.first(i),
                                           group.name,
                                           &SpawnGroupDefinition::name),
                "Spawn group names must be nonempty and unique");
        require(!group.entities.empty(), "Spawn group must contain entities");
        auto const entity_count{group.entities.size()};
        for (std::uint32_t j{}; j < entity_count; ++j) {
            auto const& id{group.entities[j]};
            auto const found{entity(id)};
            require(found != entities.end(), "Unknown entity");
            require(grouped.insert(id), "Entity belongs to more than one spawn group");
            require(found->archetype != EntityArchetype::PlayerFighter &&
                        found->spawn_time_seconds == 0.0,
                    "Explicit spawn groups cannot contain the player or scheduled entities");
        }
    }
    for (ExprIndex i{}; i < count; ++i) {
        auto const expression{logic.expressions[i]};
        require(payloads.contains(expression), "Invalid expression payload reference");
        auto const children{payloads.children(expression)};
        auto const child_count{children.size()};
        for (std::size_t j{}; j < child_count; ++j) {
            require_expression(children[j]);
        }
        require(!(expression.kind() == ExprKind::Not && child_count != 1),
                "not-of requires one expression");
        auto const row{expression.index()};
        switch (expression.kind()) {
            case ExprKind::EntityDestroyed:
                require_entity(payloads.destroyed[row].entity);
                break;
            case ExprKind::EntityReachedPosition:
                require_entity(payloads.reached_position[row].entity);
                break;
            case ExprKind::EntityKillsReached: {
                auto const& value{payloads.kills_reached[row]};
                auto const source_count{value.entities.size()};
                for (std::uint32_t j{}; j < source_count; ++j) {
                    auto const& id{value.entities[j]};
                    require_entity(id);
                    require(!std::ranges::contains(std::span{value.entities}.first(j), id),
                            "Kill sources must be distinct");
                }
                break;
            }
            case ExprKind::TimerElapsed:
                require(payloads.elapsed[row].timer < logic.timer_count,
                        "Invalid timer observation");
                break;
            case ExprKind::LatchedTrue:
            case ExprKind::LatchedFalse:
                require(payloads.latch_index(expression) < logic.latches.size(),
                        "Invalid latch observation");
                break;
            default:
                break;
        }
    }
    struct Visit {
        ExprIndex node;
        std::size_t next{};
    };
    FrameArray<std::uint8_t> states;
    states.resize(count);
    FrameArray<Visit> stack;
    for (ExprIndex index{}; index < count; ++index) {
        if (states[index]) {
            continue;
        }
        states[index] = 1;
        stack.push_back({index});
        while (!stack.empty()) {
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
                stack.pop_back();
                continue;
            }
            auto const child{children[visit.next++]};
            require(states[child] != 1, "Logic cycle");
            if (!states[child]) {
                states[child] = 1;
                stack.push_back({child});
            }
        }
    }
}
}
