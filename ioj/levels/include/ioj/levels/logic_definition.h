#pragma once
#include <ioj/levels/identifiers.h>
#include <ioj/levels/logic_indices.h>
#include <ioj/levels/logic_payload_store.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <string>
#include <vector>
namespace ioj::levels {
struct LatchDefinition {
    auto operator==(LatchDefinition const&) const -> bool = default;
    ExprIndex when{};
    ExprIndex value{};
};
struct SpawnGroupDefinition {
    auto operator==(SpawnGroupDefinition const&) const -> bool = default;
    std::string name;
    std::vector<EntityId> entities;
};
struct EventRule {
    auto operator==(EventRule const&) const -> bool = default;
    ExprIndex when{};
    std::vector<EffectRef> effects;
};
struct LogicDefinition {
    auto operator==(LogicDefinition const&) const -> bool = default;
    LogicPayloadStore payloads;
    VirtualArray<ExpressionRef> expressions{};
    VirtualArray<LatchDefinition> latches{};
    std::uint32_t timer_count{};
    VirtualArray<SpawnGroupDefinition> spawn_groups{};
    VirtualArray<EffectRef> initial_effects{};
    VirtualArray<EventRule> rules{};
};
}
