#pragma once

#include <ioj/sim/entities/entity_lookup_tables.h>
#include <ioj/sim/entities/health_table.h>
#include <ioj/sim/entities/motion_table.h>
#include <ioj/sim/tasks/executor_table.h>

namespace ioj::sim {
// Own shared entity state indexed by stable identity.
struct EntityTables {
    explicit EntityTables(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : lookups{memory}
        , health{memory}
        , locations{memory}
        , velocities{memory}
        , orientations{memory}
        , executors{memory} {}

    template <EntityType Type>
    void publish(std::span<EntityId const> const ids,
                 std::span<Team const> const teams,
                 Health const maximum) {
        auto& table{lookups.for_type(Type)};
        if constexpr (is_damageable(Type)) {
            auto const healths{health.const_view<Type>()};
            table.publish_rows(ids, teams, healths, maximum);
        } else {
            table.publish_rows(ids, teams);
        }
    }

    void gather_motion(EntityType type, std::span<EntityId const> ids) {
        locations.gather(type, ids);
        orientations.gather(type, ids);
        if (VelocityTable::is_supported_type(type)) {
            velocities.gather(type, ids);
        }
    }

    EntityLookupTables lookups;
    HealthTable health;
    LocationTable locations;
    VelocityTable velocities;
    OrientationTable orientations;
    tasks::ExecutorTable executors;
};
}
