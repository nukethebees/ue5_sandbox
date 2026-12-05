#pragma once

#include <ioj/enum_traits.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_instance_handle_storage.h>
#include <ioj/sim/entities/unowned_entity_team.h>

#include <cassert>
#include <compare>
#include <cstdint>
#include <utility>

namespace ioj::sim {
// The three-bit owner field includes an unowned code outside the playable Team range.
struct EntityInstanceHandle : EntityInstanceHandleStorage {
    constexpr EntityInstanceHandle() noexcept = default;
    constexpr explicit EntityInstanceHandle(std::uint32_t const index,
                                            Team const team,
                                            std::uint8_t const health_state) noexcept
        : EntityInstanceHandleStorage{index, std::to_underlying(team), health_state} {
        assert(is_valid_team(team));
    }

    [[nodiscard]] constexpr auto operator<=>(EntityInstanceHandle const&) const noexcept = default;

    [[nodiscard]] static constexpr auto is_valid_team(Team const team) noexcept -> bool {
        return team <= enum_max<Team> || team == unowned_entity_team;
    }
    [[nodiscard]] constexpr auto is_valid() const noexcept -> bool {
        return EntityInstanceHandleStorage::is_valid() && is_valid_team(team());
    }
    [[nodiscard]] constexpr auto team() const noexcept -> Team {
        return static_cast<Team>(EntityInstanceHandleStorage::team());
    }
    constexpr void set_team(Team const team) noexcept {
        assert(is_valid_team(team));
        EntityInstanceHandleStorage::set_team(std::to_underlying(team));
    }
    [[nodiscard]] static constexpr auto from_raw(storage_type const value) noexcept
        -> EntityInstanceHandle {
        return EntityInstanceHandle{EntityInstanceHandleStorage::from_raw(value)};
    }
    [[nodiscard]] static constexpr auto from_canonical_raw(storage_type const value) noexcept
        -> EntityInstanceHandle {
        return EntityInstanceHandle{EntityInstanceHandleStorage::from_canonical_raw(value)};
    }
  private:
    constexpr explicit EntityInstanceHandle(EntityInstanceHandleStorage const stored) noexcept
        : EntityInstanceHandleStorage{stored} {}
};
static_assert(valid_packed_value_layout<EntityInstanceHandle>());
}
