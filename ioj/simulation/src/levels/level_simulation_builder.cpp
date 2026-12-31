#include <ioj/sim/levels/level_simulation_builder.h>

#include <ioj/levels/minefield.h>
#include <ioj/require.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/entity_aabbs.h>
#include <ioj/sim/levels/level_compilation.h>
#include <ioj/sim/levels/simulation_settings.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/vector_value_math.h>

#include <utility>

namespace ioj::sim {
namespace {
auto is_finite(RigidTransform3f const& transform) noexcept -> bool {
    return is_finite(transform.location) && is_finite(transform.rotation.components);
}

}

void validate_level_simulation_init_data(LevelSimInitData const& data) {
    for (auto const type : EnumTraits<EntityType>::values) {
        auto const centre{data.collision.entity_bounds.centre(type)};
        auto const extent{data.collision.entity_bounds.half_extents(type)};
        require(is_finite(centre) && is_nonnegative_finite(extent),
                "Entity collision bounds must be finite with nonnegative extents");
    }
    if (data.player) {
        auto const& player{*data.player};
        require(is_finite(player.transform) && is_finite(player.body_transform) &&
                    is_finite(player.left_socket) && is_finite(player.right_socket) &&
                    is_finite(player.middle_socket),
                "Player geometry and socket transforms must be finite");
    }

    auto check_spawn = [&](EntityType const type,
                           Vector3f const position,
                           Quaternion4f const rotation) {
        auto const bounds{
            make_entity_world_bounds(data.collision.entity_bounds, type, position, rotation)};
        require(is_finite(bounds.min) && is_finite(bounds.max),
                "Entity collision bounds must be finite");
        auto const half_size{data.collision.grid_spec.ref().half_size()};
        for (std::size_t axis{}; axis < 3; ++axis) {
            require(bounds.min[axis] >= -half_size[axis] && bounds.min[axis] < half_size[axis] &&
                        bounds.max[axis] <= half_size[axis],
                    "Entity collision bounds are outside the collision grid");
        }
    };
    for (auto const position : data.mine_positions) {
        check_spawn(EntityType::Mine, position, Quaternion4f{});
    }
    if (data.player) {
        check_spawn(EntityType::PlayerShip,
                    data.player->transform.location,
                    data.player->transform.rotation);
    }
    auto const& fighters{data.level_events.fighter_spawns()};
    auto const fighter_locations{locations(fighters)};
    auto const fighter_directions{directions(fighters)};
    auto const fighter_count{fighters.size()};
    for (std::uint32_t row{}; row < fighter_count; ++row) {
        check_spawn(EntityType::Fighter,
                    fighter_locations[row],
                    quaternion_from_forward(fighter_directions[row]));
    }
    auto const& capitals{data.level_events.capital_spawns()};
    auto const capital_locations{locations(capitals)};
    auto const capital_rotations{rotations(capitals)};
    auto const capital_count{capitals.size()};
    for (std::uint32_t row{}; row < capital_count; ++row) {
        check_spawn(EntityType::CapitalShip, capital_locations[row], capital_rotations[row]);
    }
    auto const& turrets{data.level_events.turret_spawns()};
    auto const turret_locations{locations(turrets)};
    auto const turret_rotations{rotations(turrets)};
    auto const turret_count{turrets.size()};
    for (std::uint32_t row{}; row < turret_count; ++row) {
        check_spawn(EntityType::Turret, turret_locations[row], turret_rotations[row]);
    }
}

auto make_level_simulation_init_data(levels::LevelDefinition const& definition,
                                     LevelSimInitData inputs,
                                     LevelRunTiming timing) -> LevelSimInitData {
    auto const& settings{definition.settings()};
    validate_settings(settings);
    if (!definition.player_entity_id().empty()) {
        auto& player{inputs.player ? *inputs.player : inputs.player.emplace()};
        auto const& entity{definition.entity(definition.player_entity_id())};
        player.team = entity.team;
        player.transform = {to_quaternion(entity.rotation), entity.position};
    } else {
        require(!inputs.player, "Player input supplied for a level without a player");
    }
    apply_settings(settings, definition.grid_spec(), inputs);
    auto const& mine{settings.entity_geometry.mine};
    auto const half{mine.half_extents};
    require(!((!definition.mines().empty() || !definition.minefields().empty()) &&
              (!is_finite(half) || half.x() <= 0 || half.y() <= 0 || half.z() <= 0)),
            "Mines require finite, positive mine mesh half-extents");

    for (auto const& placement : definition.mines()) {
        inputs.mine_positions.push_back(placement.position);
    }

    for (auto const& field : definition.minefields()) {
        require(is_finite(field.position) && is_nonnegative_finite(field.half_extents),
                "Invalid minefield dimensions");

        require(levels::append_minefield_positions(field, mine, inputs.mine_positions) ==
                    field.count,
                "Too many mines");
    }

    if (timing.time_scale) {
        inputs.clock_settings.time_scale = *timing.time_scale;
    }
    if (inputs.player) {
        auto const& entity{definition.entity(definition.player_entity_id())};
        if (entity.health) {
            auto const health{entity.health->get()};
            inputs.player->health = {health, health};
        }
    }
    levels::compile_level(definition, inputs);
    validate_level_simulation_init_data(inputs);
    return inputs;
}
}
