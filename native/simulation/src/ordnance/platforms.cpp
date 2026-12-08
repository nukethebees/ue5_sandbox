#include <ioj/sim/ordnance/platforms.h>

#include <ioj/quaternion.h>
#include <ioj/settings/entity_geometry.h>
#include <ioj/sim/deterministic_bias.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/infrastructure/entities.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/team_relationships.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ioj::sim::ordnance {
namespace platform_detail {
auto turn_towards(Quaternion4d rotation,
                  Transform3d const& muzzle,
                  Vector3d direction,
                  double max_angle) -> Quaternion4d {
    auto const forward{muzzle.forward()};
    auto const cosine{std::clamp(dot(forward, direction), -1., 1.)};
    auto const angle{std::min(max_angle, std::acos(cosine))};
    if (angle <= 1.e-8) {
        return rotation;
    }

    auto axis{cross(forward, direction)};
    auto const length{size(axis)};
    axis = length > 1.e-8 ? axis / length : muzzle.right();
    auto const half{angle * .5};
    auto const vector{axis * std::sin(half)};
    return normalized(Quaternion4d{vector.x(), vector.y(), vector.z(), std::cos(half)} * rotation);
}
}

MissilePlatforms::MissilePlatforms(Settings const& config,
                                   ioj::settings::EntityGeometry const& geometry,
                                   std::pmr::memory_resource& memory)
    : settings_{config}
    , fire_socket_{.rotation = Quaternion4d{geometry.missile_platform_fire_socket.rotation},
                   .location = geometry.missile_platform_fire_socket.location}
    , platforms_{&memory}
    , ready_{&memory}
    , launches_{&memory} {}

void MissilePlatforms::prepare(LevelReadAccess level, float dt) {
    ready_.clear();
    auto const count{level.entity_ledger().issued_counts()[EntityType::MissilePlatform]};
    platforms_.resize(count);
    auto const rows{level.infrastructure().rows(EntityType::MissilePlatform)};
    auto const positions{level.entity_tables().locations.const_view<EntityType::MissilePlatform>()};
    auto const range{static_cast<double>(settings_.platform_range)};
    for (auto const& row : rows) {
        auto& state{platforms_[row.id.index()]};
        if (!level.economy().powered(row.id)) {
            state = {};
            continue;
        }
        if (state.phase == Phase::Offline) {
            auto const bias{
                make_deterministic_biases(static_cast<std::int32_t>(row.id.index()),
                                          static_cast<std::int32_t>(EntityType::MissilePlatform))};
            state.phase = Phase::Charging;
            state.remaining =
                settings_.platform_cooldown + bias.floating * settings_.platform_start_stagger;
        }
        if (state.phase == Phase::Charging) {
            state.remaining -= dt;
            if (state.remaining <= 0.) {
                state.phase = Phase::Ready;
            }
        }
        if (state.phase == Phase::Ready) {
            ready_.push_back({row.id, row.team, Vector3d{positions[row.id]}, range * range});
        }
    }
}

void MissilePlatforms::aim_and_launch(LevelReadAccess level,
                                      EntityTables& tables,
                                      float dt,
                                      std::span<MissileOrder const> orders) {
    launches_.clear();
    for (auto const order : orders) {
        auto& state{platforms_[order.launcher.index()]};
        if (state.phase == Phase::Ready) {
            state.target = order.target;
            state.phase = Phase::Aiming;
        }
    }

    auto const platforms{level.infrastructure().rows(EntityType::MissilePlatform)};
    auto const positions{tables.locations.const_view<EntityType::MissilePlatform>()};
    auto const headings{tables.orientations.const_view<EntityType::MissilePlatform>()};
    auto const radians{std::numbers::pi / 180.};
    auto const max_angle{settings_.platform_turn_degrees_per_second * radians * dt};
    auto const tolerance{std::cos(settings_.platform_aim_tolerance_degrees * radians)};
    double const range{settings_.platform_range};

    for (auto const& row : platforms) {
        auto& state{platforms_[row.id.index()]};
        if (state.phase != Phase::Aiming) {
            continue;
        }
        auto const target{state.target};
        if (!tables.lookups.has_live_handle(target)) {
            state.phase = Phase::Ready;
            state.target = {};
            continue;
        }
        Vector3d const position{positions[row.id]};
        Vector3d const destination{tables.locations.const_view(target.entity_type())[target]};
        auto const team{
            tables.lookups.for_type(target.entity_type()).entries()[target.index()].team()};
        if (!level.relationships().hostile(row.team, team) ||
            size_squared(destination - position) > range * range) {
            state.phase = Phase::Ready;
            state.target = {};
            continue;
        }

        Transform3d base{.rotation = Quaternion4d{headings[row.id]}, .location = position};
        auto muzzle{fire_socket_ * base};
        auto const delta{destination - muzzle.location};
        auto const distance{size(delta)};
        if (distance > 1.e-6) {
            base.rotation =
                platform_detail::turn_towards(base.rotation, muzzle, delta / distance, max_angle);
            tables.orientations.plan(row.id, Quaternion4f{base.rotation});
            muzzle = fire_socket_ * base;
            auto const offset{destination - muzzle.location};
            if (dot(muzzle.forward(), offset) < tolerance * size(offset)) {
                continue;
            }
        }
        launches_.push_back({row.id, target, muzzle, row.team});
        state = {.phase = Phase::Charging, .remaining = settings_.platform_cooldown};
    }
}
}
