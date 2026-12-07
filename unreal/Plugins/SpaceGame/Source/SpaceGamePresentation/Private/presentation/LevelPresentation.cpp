#include <SpaceGamePresentation/presentation/LevelPresentation.h>

#include "EnergyBombConversion.h"
#include "InstanceOrientation.h"
#include <ioj/settings/beam_presentation.h>
#include <ioj/settings/presentation.h>
#include <ioj/sim/beams/beam_types.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/health.h>
#include <ioj/team_array.h>
#include <SpaceGamePresentation/entities/TestBatchActorCore.h>
#include <SpaceGamePresentation/presentation/DepositCollectionZone.h>
#include <SpaceGamePresentation/presentation/TeamColours.h>

#include <SandboxCore/TraceScope.h>
#include <SandboxCoreEngine/VectorConversion.h>
#include <SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <Containers/Set.h>
#include <DrawDebugHelpers.h>
#include <Engine/StaticMesh.h>
#include <Engine/World.h>
#include <Math/RandomStream.h>
#include <SandboxISMCComponent.h>

namespace ioj {
static void update_repair_craft(UInstancedStaticMeshComponent& instances,
                                presentation::LevelFrame const& frame,
                                TeamArray<FLinearColor> const& colours) {
    auto const& craft{frame.repair_craft()};
    auto const count{static_cast<int32>(craft.num())};
    auto const previous_count{instances.GetInstanceCount()};
    if (count == 0 && previous_count == 0) {
        return;
    }

    for (auto index{previous_count - 1}; index >= count; --index) {
        instances.RemoveInstance(index);
    }
    auto const rotations{frame.repair_craft_rotations};
    for (int32 index{}; index < count; ++index) {
        FTransform const transform{instance_orientation(rotations, index),
                                   FVector{to_unreal(craft.locations[index])}};
        if (index < previous_count) {
            instances.UpdateInstanceTransform(index, transform, true, false, true);
        } else {
            instances.AddInstance(transform, true);
        }

        auto const colour{colours[craft.teams[index]]};
        float const rgb[]{colour.R, colour.G, colour.B};
        instances.SetCustomData(index, rgb, false);
    }
    instances.MarkRenderStateDirty();
}

static void draw_collision_chunks(UWorld const* world, presentation::LevelFrame const& frame) {
    auto const& chunks{frame.collision_chunks};
    auto const draw_chunk{[&](uint32 index, FColor colour) {
        auto const bounds{chunks.world_bounds(index)};
        FVector const min{to_unreal(bounds.min)};
        FVector const max{to_unreal(bounds.max)};
        DrawDebugBox(world, (min + max) * 0.5, (max - min) * 0.5, colour, false, 0.f);
    }};

    TSet<uint32> static_chunks;
    static_chunks.Reserve(static_cast<int32>(chunks.static_indices.size()));
    for (auto const index : chunks.static_indices) {
        static_chunks.Add(index);
    }

    for (auto const index : chunks.dynamic_indices) {
        auto const shared{static_chunks.Remove(index) != 0};
        draw_chunk(index, shared ? FColor::White : FColor::Cyan);
    }
    for (auto const index : static_chunks) {
        draw_chunk(index, FColor::Orange);
    }
}

static void draw_deposit_collection_zones(UWorld const& world,
                                          presentation::LevelFrame const& frame,
                                          double radius) {
    auto* batcher{world.GetLineBatcher(UWorld::ELineBatcherType::World)};
    if (!batcher) {
        return;
    }

    TArray<FBatchedLine> lines;
    for (auto const& batch : frame.infrastructure) {
        if (batch.type == sim::EntityType::ResourceDeposit) {
            auto const count{batch.locations.num()};
            for (uint32 row{}; row < count; ++row) {
                append_deposit_collection_zone(
                    lines, FVector{to_unreal(batch.locations[row])}, radius, 0.f);
            }
        }
    }
    if (!lines.IsEmpty()) {
        batcher->DrawLines(lines);
    }
}

static void draw_player_target_lines(UWorld const* world, presentation::LevelFrame const& frame) {
    if (!frame.player || !frame.player->status.health.is_alive()) {
        return;
    }

    auto const player_id{frame.player->id};
    auto const end{to_unreal(frame.player->transform.location)};
    auto const draw_attackers{[&](presentation::AgentDisplayBatch const& attackers,
                                  presentation::TargetView const& targets) {
        auto const count{attackers.num()};
        for (std::uint32_t i{}; i < count; ++i) {
            if (targets.ids[i] == player_id && sim::is_alive(attackers.health(i))) {
                FVector const start{to_unreal(attackers.locations[i])};
                DrawDebugLine(world, start, end, FColor::Red, false, 0.f, 0, 10.f);
            }
        }
    }};

    draw_attackers(frame.fighters(), frame.fighter_targets);
    draw_attackers(frame.turrets(), frame.turret_targets);
}

FLevelPresentation::FLevelPresentation(FLevelPresentationComponents const& components,
                                       FLevelVisualConfig visual_config,
                                       TOptional<FPlayerPresentationResources> player_resources,
                                       presentation::LevelFrame const& frame,
                                       FGameAudioFacade audio)
    : config{MoveTemp(visual_config)}
    , audio_{audio}
    , team_colours_{make_team_colour_cache(config.presentation.team_colours)}
    , sparks{*components.sparks}
    , lasers{*components.lasers, config.presentation.laser_projectiles, team_colours_}
    , capital_ships{*components.capital_ships,
                    *components.dying_capital_ships,
                    *components.bombs,
                    team_colours_}
    , capital_ship_fighters{*components.fighters, team_colours_}
    , turrets{*components.turrets, team_colours_}
    , spinners{*components.spinners}
    , bombs_{*components.bombs}
    , beams_{*components.beams}
    , repair_craft_{*components.repair_craft}
    , world_meshes_{components.world_meshes} {
    check(player_resources.IsSet() == frame.player.has_value());
    if (player_resources.IsSet()) {
        player_.Emplace(
            player_resources.GetValue(), config.presentation.player_ship, *frame.player);
    }
    auto const& debug{config.presentation.debug};
    capital_ship_fighters.enable_target_debug_drawing = debug.fighter_debug_targets();
    capital_ship_fighters.enable_ship_location_debug_drawing = debug.fighter_debug_locations();
    turrets.draw_target_arrows_enabled = debug.turret_debug_targets();
    turrets.draw_debug_entity_info_enabled = debug.turret_debug_entities();
    turrets.debug_status_text_offset =
        to_unreal(config.presentation.turrets.debug_status_text_offset);
    lasers.set_actor_config(&config.laser_projectiles);
    lasers.set_spark_effects(sparks);
    capital_ships.set_actor_config(&config.capital_ships, config.presentation.capital_ships);
    capital_ship_fighters.set_actor_config(&config.fighters);
    turrets.set_actor_config(&config.turrets);
    spinners.set_actor_config(&config.tube_spinners);

    beams_.ClearInstances();
    bombs_.clear_bombs();
    lasers.clear_runtime_state_presentation();
    capital_ships.clear_runtime_state_presentation();
    capital_ship_fighters.clear_runtime_state_presentation();
    turrets.clear_runtime_state_presentation();
    spinners.clear_runtime_state_presentation();
    repair_craft_.ClearInstances();
    batch::configure_ismc(repair_craft_,
                          {.mobility = EComponentMobility::Movable,
                           .mesh = config.repair_craft.mesh.Get(),
                           .num_custom_data_floats = 3});
    update_repair_craft(repair_craft_, frame, team_colours_);
    for (int32 slot{}; slot < world_meshes_.Num(); ++slot) {
        auto& instances{*world_meshes_[slot]};
        instances.ClearInstances();
        batch::configure_ismc(instances,
                              {.mobility = EComponentMobility::Movable,
                               .mesh = config.world_meshes.mesh(static_cast<EWorldMesh>(slot)),
                               .num_custom_data_floats = 3});
    }
    update_world_meshes(frame);
    update_beams(frame);
    capital_ships.begin_play_presentation(frame.capitals(), frame.capital_rotations);
    capital_ship_fighters.begin_play_presentation(
        frame.fighters(), frame.fighter_aim, frame.fighter_targets);
    turrets.begin_play_presentation(frame.turrets(), frame.turret_rotations);
    spinners.begin_play_presentation(frame.spinners().locations, frame.spinner_rotations);
    lasers.begin_play_presentation(frame.lasers, config.laser_instance_reserve);
}

static auto world_mesh_slot(sim::EntityType type, sim::InfrastructureEntity const& entity)
    -> EWorldMesh {
    switch (type) {
        case sim::EntityType::Mine:
            return EWorldMesh::Mine;
        case sim::EntityType::Asteroid:
            return EWorldMesh::Asteroid;
        case sim::EntityType::ResourceDeposit:
            return EWorldMesh::ResourceDeposit;
        case sim::EntityType::PowerNode:
            return entity.power_node_mode == sim::PowerNodeMode::Generator ? EWorldMesh::Generator
                                                                           : EWorldMesh::Relay;
        case sim::EntityType::PointsFactory:
            return EWorldMesh::PointsFactory;
        case sim::EntityType::ResourceBuilding:
            return entity.resource_building_mode == sim::ResourceBuildingMode::Producer
                     ? EWorldMesh::Producer
                     : EWorldMesh::Consumer;
        case sim::EntityType::Transport:
            return EWorldMesh::Transport;
        case sim::EntityType::MissilePlatform:
            return EWorldMesh::MissilePlatform;
        case sim::EntityType::Missile:
            return EWorldMesh::Missile;
        default:
            checkNoEntry();
            return EWorldMesh::Count;
    }
}

void FLevelPresentation::update_world_meshes(presentation::LevelFrame const& frame) {
    SANDBOX_TRACE_SCOPE("UE world meshes");
    std::array<int32, static_cast<std::size_t>(EWorldMesh::Count)> counts{};
    for (auto const& batch : frame.infrastructure) {
        auto const row_count{batch.rows.size()};
        for (std::size_t row{}; row < row_count; ++row) {
            auto rotation{instance_orientation(batch.orientations, row)};
            if (batch.type == sim::EntityType::Asteroid) {
                FRandomStream random{static_cast<int32>(batch.ids[row].index())};
                auto const axis{random.VRand()};
                auto const speed{config.presentation.asteroid_spin_degrees_per_second *
                                 random.FRandRange(0.5f, 1.f)};
                rotation *= FQuat{axis, FMath::DegreesToRadians(spin_seconds_ * speed)};
            }

            auto const slot{static_cast<int32>(world_mesh_slot(batch.type, batch.rows[row]))};
            auto& instances{*world_meshes_[slot]};
            auto const instance{counts[slot]++};
            FTransform const transform{rotation, FVector{to_unreal(batch.locations[row])}};
            if (instance < instances.GetInstanceCount()) {
                instances.UpdateInstanceTransform(instance, transform, true, false, true);
            } else {
                instances.AddInstance(transform, true);
            }

            auto const colour{batch.teams.empty() ? FLinearColor::White
                                                  : team_colours_[batch.teams[row]]};
            float const rgb[]{colour.R, colour.G, colour.B};
            instances.SetCustomData(instance, rgb, false);
        }
    }

    for (int32 slot{}; slot < world_meshes_.Num(); ++slot) {
        auto& instances{*world_meshes_[slot]};
        auto const previous{instances.GetInstanceCount()};
        for (int32 row{previous - 1}; row >= counts[slot]; --row) {
            instances.RemoveInstance(row);
        }
        if (previous != 0) {
            instances.MarkRenderStateDirty();
        }
    }
}

static auto beam_presentation(settings::Presentation const& styles, sim::beams::BeamStyle style)
    -> settings::BeamPresentation const& {
    using enum sim::beams::BeamStyle;
    switch (style) {
        case Attack:
            return styles.attack_beam;
        case Repair:
            return styles.repair_beam;
        case Power:
            return styles.power_beam;
        case TurretSupply:
            return styles.turret_supply_beam;
    }

    checkNoEntry();
    return styles.attack_beam;
}

void FLevelPresentation::update_beams(presentation::LevelFrame const& frame) {
    SANDBOX_TRACE_SCOPE("UE beams");
    auto const& beams{frame.beams};
    auto const previous_count{beam_instances_.Num()};
    if (beams.styles.empty()) {
        if (previous_count > 0) {
            beams_.ClearInstances();
            beam_instances_.Reset();
        }
        return;
    }

    auto const mesh_bounds{beams_.GetStaticMesh()->GetBounds()};
    auto const count{beams.styles.size()};
    int32 index{};
    bool changed{};
    for (std::size_t row{}; row < count; ++row) {
        if (!beams.visible[row]) {
            continue;
        }

        BeamInstance const instance{beams.starts[row],
                                    beams.ends[row],
                                    beams.radii[row],
                                    beams.teams[row],
                                    beams.styles[row]};
        if (index < previous_count && beam_instances_[index] == instance) {
            ++index;
            continue;
        }

        FVector const start{to_unreal(instance.start)};
        FVector const end{to_unreal(instance.end)};
        auto const delta{end - start};
        auto const length{delta.Size()};
        if (length <= UE_SMALL_NUMBER) {
            continue;
        }

        auto const& style{beam_presentation(config.presentation, instance.style)};
        auto const radius{instance.style == sim::beams::BeamStyle::Attack && instance.radius > 0.f
                              ? instance.radius
                              : style.radius};
        auto const rotation{FQuat::FindBetweenNormals(FVector::UpVector, delta / length)};
        FVector const scale{radius / mesh_bounds.BoxExtent.X,
                            radius / mesh_bounds.BoxExtent.Y,
                            length / (2.0 * mesh_bounds.BoxExtent.Z)};
        auto const centre{(start + end) * 0.5};
        FTransform const transform{
            rotation, centre - rotation.RotateVector(mesh_bounds.Origin * scale), scale};
        if (index < previous_count) {
            beams_.UpdateInstanceTransform(index, transform, true, false, true);
            beam_instances_[index] = instance;
        } else {
            beams_.AddInstance(transform, true);
            beam_instances_.Add(instance);
        }

        auto const colour{team_colours_[instance.team] * style.brightness};
        float const rgb[]{colour.R, colour.G, colour.B};
        beams_.SetCustomData(index, rgb, false);
        ++index;
        changed = true;
    }

    for (auto tail{previous_count - 1}; tail >= index; --tail) {
        beams_.RemoveInstance(tail);
    }
    if (index < previous_count) {
        beam_instances_.SetNum(index, EAllowShrinking::No);
    }
    if (changed || index < previous_count) {
        beams_.MarkRenderStateDirty();
    }
}

void FLevelPresentation::play_death_effects(presentation::FrameEvents const& events) {
    SANDBOX_TRACE_SCOPE("UE death effects");
    auto const count{events.victims.size()};
    check(count == events.death_locations.size());
    {
        SANDBOX_TRACE_SCOPE("UE death audio");
        for (auto const& location : events.death_locations) {
            audio_.play_entity_death(FVector{to_unreal(location)});
        }
    }

    SANDBOX_TRACE_SCOPE("UE death explosions");
    using enum sim::EntityType;
    for (auto& centres : death_centres_) {
        centres.Reset();
    }
    auto const turret_offset{FVector3f{to_unreal(config.presentation.turrets.death_effect_offset)}};
    for (std::size_t row{}; row < count; ++row) {
        auto const type{events.victims[row].entity_type()};
        switch (type) {
            case sim::EntityType::PlayerShip:
            case sim::EntityType::Fighter:
            case sim::EntityType::RepairCraft:
                death_centres_[type].Emplace(to_unreal(events.death_locations[row]));
                break;
            case sim::EntityType::Turret:
                death_centres_[type].Add(FVector3f{to_unreal(events.death_locations[row])} +
                                         turret_offset);
                break;
            case sim::EntityType::CapitalShip:
            case sim::EntityType::TubeSpinner:
            case sim::EntityType::Mine:
            case sim::EntityType::Asteroid:
            case sim::EntityType::ResourceDeposit:
            case sim::EntityType::PowerNode:
            case sim::EntityType::PointsFactory:
            case sim::EntityType::ResourceBuilding:
            case sim::EntityType::Transport:
            case sim::EntityType::MissilePlatform:
            case sim::EntityType::Missile:
                break;
        }
    }
    auto const& styles{config.presentation};
    bombs_.spawn_bombs(death_centres_[PlayerShip], to_unreal(styles.player_ship.death_bomb));
    bombs_.spawn_bombs(death_centres_[Fighter], to_unreal(styles.fighters.death_bomb));
    bombs_.spawn_bombs(death_centres_[RepairCraft], to_unreal(styles.repair_craft.death_bomb));
    bombs_.spawn_bombs(death_centres_[Turret], to_unreal(styles.turrets.death_bomb));
}

void FLevelPresentation::tick(float const dt, presentation::LevelFrame const& frame) {
    if (config.observer_deposit_zone_radius > 0.) {
        draw_deposit_collection_zones(
            *lasers.instances->GetWorld(), frame, config.observer_deposit_zone_radius);
    }

    if (config.show_collision_chunks) {
        draw_collision_chunks(lasers.instances->GetWorld(), frame);
    }

    if (config.show_player_target_lines) {
        draw_player_target_lines(lasers.instances->GetWorld(), frame);
    }

    auto const simulation_advanced{!frame.events.ticks.empty()};
    if (simulation_advanced) {
        capital_ships.update_visual_data(frame.events.capital_changes);
    }

    capital_ships.tick_death_sequences(dt);
    spin_seconds_ += dt;
    update_world_meshes(frame);
    if (!simulation_advanced) {
        sparks.commit(dt);
        return;
    }

    for (auto const event : frame.events.player) {
        if (event == sim::player::PlayerEventKind::ShotFired) {
            audio_.play_player_laser();
        }
    }
    play_death_effects(frame.events);
    for (auto const& blast : frame.events.blasts) {
        FEnergyBombSettings settings;
        switch (blast.kind) {
            case sim::ordnance::BlastKind::Mine:
                settings = to_unreal(config.presentation.mine_blast);
                break;
            case sim::ordnance::BlastKind::PlayerMissile:
                settings = to_unreal(config.presentation.player_missile_blast);
                break;
            case sim::ordnance::BlastKind::Missile:
                settings = to_unreal(config.presentation.missile_blast);
                break;
        }
        settings.radius = blast.radius;
        bombs_.spawn_bomb(FVector{to_unreal(blast.location)}, settings);
    }
    if (player_.IsSet()) {
        player_->tick(*frame.player, frame.events.player);
    }
    auto const& events{frame.events};
    update_beams(frame);
    update_repair_craft(repair_craft_, frame, team_colours_);
    turrets.update_visual_data(events.turret_changes);
    {
        SANDBOX_TRACE_SCOPE("UE fighters");
        capital_ship_fighters.update_visual_data(frame.fighters(), frame.fighter_aim);
    }
    spinners.update_visual_data(frame.spinners().locations, frame.spinner_rotations);
    {
        SANDBOX_TRACE_SCOPE("UE lasers");
        lasers.update_ismc(frame.lasers);
        lasers.queue_hit_sparks(events.impacts, events.base_tick, events.ticks);
    }
    capital_ships.validate_array_sizes(static_cast<int32>(frame.capitals().num()));
    turrets.validate_array_sizes(static_cast<int32>(frame.turrets().num()));
    spinners.validate_array_sizes(static_cast<int32>(frame.spinners().num()));
    lasers.end_tick_presentation();
    capital_ship_fighters.commit_visual_data(frame.fighters().locations, frame.fighter_targets);
    turrets.draw_debugging_shapes(frame.turrets(), frame.turret_targets);
    spinners.commit_visual_data();
    sparks.commit(dt);
}

} // namespace ioj
