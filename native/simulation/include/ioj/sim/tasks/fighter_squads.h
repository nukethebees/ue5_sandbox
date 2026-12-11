#pragma once

#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/motion_table.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class EntityLedger;
}

namespace ioj::sim::tasks {
struct FighterSquad {
    static constexpr std::uint32_t capacity{8};

    [[nodiscard]] auto live_members() const -> std::span<EntityId const> {
        return {members.data(), count};
    }

    Team team{};
    std::array<EntityId, capacity> members{};
    std::uint32_t count{};
    Vector3d centre{};
};

class FighterSquads {
  public:
    explicit FighterSquads(std::pmr::memory_resource& memory)
        : squads_{&memory}
        , merge_queue_{&memory} {}

    void reconcile(EntityLedger const& ledger,
                   LocationTable const& locations,
                   std::pmr::memory_resource& scratch);
    // Slot indices are permanent squad IDs. Empty slots are retired.
    [[nodiscard]] auto squads() const -> std::span<FighterSquad const> { return squads_; }

  private:
    std::pmr::vector<FighterSquad> squads_;
    std::pmr::vector<std::size_t> merge_queue_;
    std::uint32_t issued_fighters_{};
};
}
