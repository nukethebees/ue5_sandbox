#include <ioj/sim/levels/level_simulation_builder.h>

#include <ioj/column_math.h>
#include <ioj/expected.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/collision/collision_grid.h>
#include <ioj/sim/collision/entity_world_bounds.h>
#include <ioj/sim/levels/level_compilation.h>
#include <ioj/sim/levels/simulation_settings.h>
#include <ioj/vector_value_math.h>

#include <cmath>
#include <format>
#include <limits>
#include <string_view>
#include <utility>

namespace ioj::sim {
namespace {
auto is_finite(Transform3d const& transform) -> bool {
    return is_finite(Vector3f{transform.location}) && is_finite(Vector3f{transform.scale}) &&
           is_finite(transform.rotation.components);
}

auto validate_collision_mesh(settings::MeshBounds mesh,
                             std::string_view role,
                             LevelSimulationBuildErrors& errors) -> bool {
    if (is_finite(mesh.centre) && is_positive_finite(mesh.half_extents)) {
        return true;
    }
    errors.emplace_back(
        std::format("{} requires finite collision bounds with positive size on every axis. Export "
                    "entity geometry after assigning simple mesh collision.",
                    role));
    return false;
}

}

auto validate_playable_level(levels::LevelDefinition const& definition)
    -> LevelSimulationValidationResult {
    return make_level_simulation_init_data(definition, {}, {}).transform([](auto&&) {});
}

auto validate_entity_geometry(settings::Settings const& settings)
    -> LevelSimulationValidationResult {
    LevelSimInitData preview;
    preview.player.emplace();
    apply_settings(settings, preview);
    auto const& bounds{preview.collision.entity_bounds};
    LevelSimulationBuildErrors errors;
    for (auto const type : EnumTraits<EntityType>::values) {
        validate_collision_mesh(bounds.mesh_bounds(type), to_string(type), errors);
    }
    validate_collision_mesh(settings.entity_geometry.relay, "Power relay", errors);
    validate_collision_mesh(
        settings.entity_geometry.resource_producer, "Resource producer", errors);
    if (!errors.empty()) {
        return ioj::err<LevelSimulationValidationResult>(std::move(errors));
    }
    return validate_level_simulation_init_data(preview);
}

auto validate_level_simulation_init_data(LevelSimInitData const& data)
    -> LevelSimulationValidationResult {
    LevelSimulationBuildErrors errors;
    if (!collision::is_configured(data.collision.grid_spec)) {
        errors.emplace_back("Collision grid requires positive dimensions and finite cell sizes");
    } else if (!is_finite(collision::grid_half_size(data.collision.grid_spec))) {
        errors.emplace_back("Collision grid extents must be finite");
    }
    auto const validate_bounds = [&](settings::MeshBounds const mesh) {
        if (!is_finite(mesh.centre) || !is_nonnegative_finite(mesh.half_extents)) {
            errors.emplace_back("Entity collision bounds must be finite with nonnegative extents");
        }
    };
    auto const& local_bounds{data.collision.entity_bounds};
    for (auto const type : EnumTraits<EntityType>::values) {
        validate_bounds(local_bounds.mesh_bounds(type));
    }
    validate_bounds(local_bounds.mesh_bounds(EntityType::PowerNode, PowerNodeMode::Relay));
    validate_bounds(local_bounds.mesh_bounds(
        EntityType::ResourceBuilding, PowerNodeMode::Generator, ResourceBuildingMode::Producer));
    if (data.player) {
        auto const& player{*data.player};
        if (!is_finite(player.transform) || !is_finite(player.body_transform) ||
            !is_finite(player.left_socket) || !is_finite(player.right_socket) ||
            !is_finite(player.middle_socket)) {
            errors.emplace_back("Player geometry and socket transforms must be finite");
        }
    }
    if (!errors.empty()) {
        return ioj::err<LevelSimulationValidationResult>(std::move(errors));
    }

    auto check_spawn = [&](EntityType const type,
                           Vector3f const position,
                           Quaternion4f const rotation,
                           PowerNodeMode const mode = PowerNodeMode::Generator,
                           ResourceBuildingMode const building = ResourceBuildingMode::Consumer) {
        if (!validate_collision_mesh(
                local_bounds.mesh_bounds(type, mode, building), to_string(type), errors)) {
            return;
        }
        auto const bounds{collision::make_entity_world_bounds(
            local_bounds, type, position, rotation, mode, building)};
        if (!is_finite(bounds.min) || !is_finite(bounds.max)) {
            errors.emplace_back("Entity collision bounds must be finite");
            return;
        }
        auto const half_size{collision::grid_half_size(data.collision.grid_spec)};
        for (std::size_t axis{}; axis < 3; ++axis) {
            if (bounds.min[axis] < -half_size[axis] || bounds.min[axis] >= half_size[axis] ||
                bounds.max[axis] > half_size[axis]) {
                errors.emplace_back("Entity collision bounds are outside the collision grid");
                return;
            }
        }
    };
    if (data.player) {
        check_spawn(EntityType::PlayerShip,
                    Vector3f{data.player->transform.location},
                    Quaternion4f{data.player->transform.rotation});
    }
    auto const fighters{data.level_events.fighter_spawns().const_view()};
    auto const fighter_locations{fighters.view_locations().resolve()};
    auto const fighter_directions{fighters.view_directions().resolve()};
    auto const fighter_count{fighters.num()};
    for (std::uint32_t row{}; row < fighter_count; ++row) {
        check_spawn(EntityType::Fighter,
                    fighter_locations[row],
                    to_quaternion(direction_to_rotation(fighter_directions[row])));
    }
    auto const capitals{data.level_events.capital_spawns().const_view()};
    auto const capital_count{capitals.num()};
    if (capital_count > 0 && data.fighters.max_live_auto_spawned_fighters.get() > 0) {
        validate_collision_mesh(
            local_bounds.mesh_bounds(EntityType::Fighter), "Capital-launched fighter", errors);
    }

    for (std::uint32_t row{}; row < capital_count; ++row) {
        check_spawn(EntityType::CapitalShip,
                    vector_at(capitals.view_locations(), row),
                    to_quaternion(rotation_at(capitals.view_rotations(), row)));
    }
    auto const repair_craft{data.level_events.repair_craft_spawns().const_view()};
    auto const repair_locations{repair_craft.view_locations().resolve()};
    auto const repair_rotations{repair_craft.view_rotations().resolve()};
    auto const repair_count{repair_craft.num()};
    for (std::uint32_t row{}; row < repair_count; ++row) {
        check_spawn(EntityType::RepairCraft,
                    vector_at(repair_locations, row),
                    to_quaternion(rotation_at(repair_rotations, row)));
    }

    auto const turrets{data.level_events.turret_spawns().const_view()};
    auto const infrastructure{data.level_events.infrastructure_spawns()};
    auto const groups{data.level_events.spawn_groups().const_view()};
    auto launches_missiles{data.player.has_value()};
    for (std::uint32_t group{}; group < groups.num(); ++group) {
        auto const type{groups.types()[group]};
        launches_missiles = launches_missiles || type == EntityType::MissilePlatform;
        if (is_infrastructure(type)) {
            for (auto const& spawn :
                 infrastructure.subspan(groups.offsets()[group], groups.counts()[group].value())) {
                check_spawn(type,
                            Vector3f{spawn.position},
                            to_quaternion(spawn.entity.rotation),
                            spawn.entity.power_node_mode,
                            spawn.entity.resource_building_mode);
            }
        }
    }
    if (launches_missiles) {
        validate_collision_mesh(local_bounds.mesh_bounds(EntityType::Missile), "Missile", errors);
    }

    auto const turret_count{turrets.num()};
    for (std::uint32_t row{}; row < turret_count; ++row) {
        check_spawn(EntityType::Turret,
                    vector_at(turrets.view_locations(), row),
                    to_quaternion(rotation_at(turrets.view_rotations(), row)));
    }
    auto const spinners{data.level_events.spinner_spawns().const_view()};
    auto const spinner_count{spinners.num()};
    auto const spinner_yaws{spinners.yaws()};
    auto const initial_fire_points{spinners.initial_fire_point_indices()};
    for (std::uint32_t row{}; row < spinner_count; ++row) {
        auto const fire_point{initial_fire_points[row]};
        if (static_cast<std::size_t>(fire_point.get()) >= data.spinners.fire_point_offsets.size()) {
            errors.emplace_back("Spinner initial fire point is outside its configured fire points");
        }
        check_spawn(EntityType::TubeSpinner,
                    vector_at(spinners.view_locations(), row),
                    to_quaternion(Rotator3f{0.f, spinner_yaws[row], 0.f}));
    }
    if (!errors.empty()) {
        return ioj::err<LevelSimulationValidationResult>(std::move(errors));
    }
    return {};
}

auto make_level_simulation_init_data(levels::LevelDefinition const& definition,
                                     LevelSimInitData inputs,
                                     settings::Settings const& settings,
                                     LevelRunTiming timing,
                                     PlayerParticipation player_participation)
    -> LevelSimulationBuildResult {
    auto resolved{validate_settings(settings)};
    if (!resolved) {
        LevelSimulationBuildErrors errors;
        for (auto const& error : resolved.error()) {
            errors.push_back(std::format("{}: {}", error.node_path, error.message));
        }
        return ioj::err<LevelSimulationBuildResult>(std::move(errors));
    }
    if (player_participation == PlayerParticipation::Omit) {
        inputs.player.reset();
    } else if (!definition.player_entity_id().empty()) {
        auto& player{inputs.player ? *inputs.player : inputs.player.emplace()};
        auto const& entity{definition.entity(definition.player_entity_id())};
        player.team = *entity.team;
        player.transform.location = entity.position;
        player.transform.rotation = to_quaternion(entity.rotation);
    } else if (inputs.player) {
        return ioj::err<LevelSimulationBuildResult>(
            1, "Player input was supplied for a level without a player entity");
    }
    apply_settings(settings, inputs);
    auto const grid{inputs.collision.grid_spec};
    auto const half_size{collision::grid_half_size(grid)};
    auto const boxes{definition.static_collision()};
    if (boxes.size() > std::numeric_limits<std::uint16_t>::max()) {
        return ioj::err<LevelSimulationBuildResult>(1,
                                                    "Static geometry exceeds 65535 indexed boxes");
    }
    std::uint64_t static_memberships{};
    for (auto const& box : boxes) {
        for (std::size_t axis{}; axis < 3; ++axis) {
            auto const min{box.min[axis]};
            auto const max{box.max[axis]};
            if (!std::isfinite(min) || !std::isfinite(max) || min > max || min < -half_size[axis] ||
                min >= half_size[axis] || max > half_size[axis]) {
                return ioj::err<LevelSimulationBuildResult>(
                    1, "Static collision box is invalid or outside the collision grid");
            }
        }

        auto const cells{collision::to_cell_coord_bounds(grid, box.min, box.max)};
        static_memberships += collision::covered_cell_count(cells.min, cells.max);
        if (static_memberships > std::numeric_limits<std::uint32_t>::max()) {
            return ioj::err<LevelSimulationBuildResult>(
                1, "Static collision box memberships exceed uint32 capacity");
        }
        inputs.collision.static_bounds.add(box.min, box.max);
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
    auto compiled{levels::compile_level(definition, inputs)};
    if (!compiled) {
        return ioj::err<LevelSimulationBuildResult>(std::move(compiled.error()));
    }
    if (timing.duration) {
        auto ticks{
            levels::compile_timer_duration(*timing.duration, inputs.clock_settings.tick_rate)};
        if (!ticks) {
            return ioj::err<LevelSimulationBuildResult>(std::move(ticks.error()));
        }
        auto& events{inputs.level_events};
        auto const timer{inputs.timers.start_run_limit(*ticks)};
        auto const elapsed{inputs.conditions.add_timer_elapsed(timer)};
        std::array const effects{events.add_stop_event(RunEndReason::DurationReached)};
        events.add_trigger(elapsed, effects);
    }
    if (auto valid{validate_level_simulation_init_data(inputs)}; !valid) {
        return ioj::err<LevelSimulationBuildResult>(std::move(valid.error()));
    }
    return inputs;
}

auto make_level_simulation_init_data(levels::LevelDefinition const& definition,
                                     LevelSimInitData inputs,
                                     LevelRunTiming timing) -> LevelSimulationBuildResult {
    return make_level_simulation_init_data(
        definition, std::move(inputs), definition.settings(), timing);
}
}
