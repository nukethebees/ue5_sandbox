#include "SpaceGamePresentation/presentation/CapitalPresentation.h"

#include "EnergyBombConversion.h"
#include <ioj/column_math.h>
#include <ioj/presentation/capital_explosion_timing.h>
#include <SpaceGamePresentation/entities/TestBatchActorCore.h>
#include <SpaceGamePresentation/entities/TestTeamConversion.h>
#include <SpaceGamePresentation/entities/TestTeamVisualData.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <SandboxCore/array_checks.h>
#include <SandboxCoreEngine/RotatorConversion.h>
#include <SandboxCoreEngine/uobject_utils.h>
#include <SandboxCoreEngine/VectorConversion.h>
#include <SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <Engine/StaticMesh.h>

namespace ioj {
FCapitalPresentation::FCapitalPresentation(UInstancedStaticMeshComponent& live_hulls,
                                           UInstancedStaticMeshComponent& dying_hulls,
                                           UEnergyBombRendererComponent& bombs)
    : instances{&live_hulls}
    , dying_hulls_{dying_hulls}
    , bombs_{bombs} {}

void
    FCapitalPresentation::set_actor_config(FCapitalShipConfig const* const new_config,
                                           settings::CapitalPresentation const& settings) noexcept {
    actor_config = new_config;
    settings_ = &settings;
}

void FCapitalPresentation::clear_runtime_state_presentation() {
    instances->ClearInstances();
    dying_hulls_.ClearInstances();
    death_sequences_.Reset();
}

void FCapitalPresentation::begin_play_presentation(presentation::AgentDisplayBatch const& entities,
                                                   presentation::rotators3f::ConstView rotations) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FCapitalPresentation::begin_play_presentation);

    auto* const world{instances->GetWorld()};
    if (!actor_config) {
        UE_LOG(LogSandbox, Fatal, TEXT("FCapitalPresentation actor_config is nullptr."));
    }
    fatal_if_uobject_ptrs_invalid({
        SANDBOX_NAMED_UOBJECT_PTR(world),
        SANDBOX_NAMED_UOBJECT_PTR(actor_config->mesh.Get()),
        SANDBOX_NAMED_UOBJECT_PTR(actor_config->team_visual_data.Get()),
    });

    configure_ismc();
    add_initial_visual_instances(entities, rotations);
    validate_array_sizes(static_cast<int32>(entities.num()));
}

void FCapitalPresentation::update_visual_data(presentation::InstanceChanges const& changes) {
    if (changes.kinds.empty()) {
        return;
    }

    auto const colours{
        UTestTeamVisualData::build_team_colour_cache(actor_config->team_visual_data)};
    auto const count{changes.kinds.size()};
    for (std::uint32_t row{}; row < count; ++row) {
        if (changes.kinds[row] == sim::EntityFrameChangeKind::RemoveSwap) {
            start_death_sequence(changes.indices[row]);
            instances->RemoveInstance(changes.indices[row]);
        } else {
            FTransform const transform{FRotator{to_unreal(changes.rotations[row])},
                                       FVector{to_unreal(changes.locations[row])}};
            if (changes.kinds[row] == sim::EntityFrameChangeKind::Move) {
                instances->UpdateInstanceTransform(
                    changes.indices[row], transform, is_world_space, false, true);
                continue;
            }
            auto const index{instances->AddInstance(transform, is_world_space)};
            check(index == static_cast<int32>(changes.indices[row]));
            auto const colour{colours[to_unreal(changes.teams[row])]};
            float const rgb[]{colour.R, colour.G, colour.B};
            instances->SetCustomData(index, rgb, false);
        }
    }
    instances->MarkRenderStateDirty();
}

void FCapitalPresentation::configure_ismc() {
    batch::FIsmcConfig const config{
        .mobility = EComponentMobility::Movable,
        .mesh = actor_config->mesh.Get(),
        .material = actor_config->material.Get(),
        .num_custom_data_floats = n_custom_ismc_floats,
    };
    batch::configure_ismc(*instances, config);
    batch::configure_ismc(dying_hulls_, config);
}

void FCapitalPresentation::add_initial_visual_instances(
    presentation::AgentDisplayBatch const& entities,
    presentation::rotators3f::ConstView rotations) {
    auto const n_to_add{static_cast<int32>(entities.num())};

    if (n_to_add == 0) {
        return;
    }

    auto const colour_cache{
        UTestTeamVisualData::build_team_colour_cache(actor_config->team_visual_data)};
    TArray<float> custom_data;
    custom_data.SetNumUninitialized(n_to_add * n_custom_ismc_floats, EAllowShrinking::No);
    auto const teams{entities.teams};

    for (int32 i{0}; i < n_to_add; ++i) {
        auto const base{i * n_custom_ismc_floats};
        auto const& colour{colour_cache[to_unreal(teams[i])]};
        custom_data[base + 0] = colour.R;
        custom_data[base + 1] = colour.G;
        custom_data[base + 2] = colour.B;
    }

    auto const locations{entities.locations};
    TArray<FTransform> transforms;
    transforms.Reserve(n_to_add);
    auto const pitches{rotations.pitches};
    auto const yaws{rotations.yaws};
    auto const rolls{rotations.rolls};
    for (int32 index{}; index < n_to_add; ++index) {
        transforms.Emplace(
            FRotator{to_unreal(Rotator3f{pitches[index], yaws[index], rolls[index]})},
            FVector{to_unreal(locations[index])});
    }
    constexpr bool return_indices{false};
    constexpr bool update_navigation{false};
    instances->AddInstances(transforms, return_indices, is_world_space, update_navigation);
    instances->SetCustomData(0, n_to_add - 1, custom_data, true);
}

void FCapitalPresentation::start_death_sequence(int32 live_index) {
    FTransform world_transform;
    bool const found{instances->GetInstanceTransform(live_index, world_transform, true)};
    check(found);
    auto const dying_index{dying_hulls_.AddInstance(world_transform, true)};
    auto const rgb{MakeArrayView(instances->PerInstanceSMCustomData)
                       .Slice(live_index * n_custom_ismc_floats, n_custom_ismc_floats)};
    dying_hulls_.SetCustomData(dying_index, rgb, true);

    auto const sequence_index{death_sequences_.Add(FDeathSequence{world_transform})};
    check(dying_index == sequence_index);
}

void FCapitalPresentation::tick_death_sequences(float dt) {
    if (death_sequences_.IsEmpty()) {
        return;
    }

    static FVector const hull_points[]{
        {-0.65, 1.0, 0.15},
        {0.72, -0.15, 1.0},
        {-1.0, -0.1, -0.25},
        {0.40, -1.0, 0.20},
        {-0.25, 0.25, -1.0},
        {0.88, 1.0, -0.15},
        {-0.42, -0.80, 1.0},
        {1.0, -0.45, -0.30},
        {-0.72, -1.0, -0.15},
        {0.65, 0.30, -1.0},
        {-1.0, 0.60, 0.25},
        {0.15, 1.0, 0.55},
        {0.10, 0.65, 1.0},
        {1.0, 0.15, -0.70},
        {-0.10, -1.0, 0.55},
        {-0.80, -0.10, -1.0},
        {-1.0, -0.65, 0.40},
        {1.0, 0.20, 0.15},
    };
    presentation::CapitalExplosionTiming const timing{
        .small_count = settings_->n_small_explosions,
        .interval = settings_->time_between_explosions,
        .finale_delay = settings_->large_explosion_delay,
    };
    auto const bounds{actor_config->mesh->GetBounds()};
    for (auto index{death_sequences_.Num() - 1}; index >= 0; --index) {
        auto& sequence{death_sequences_[index]};
        sequence.elapsed += dt;
        auto const& transform{sequence.hull_transform};
        while (sequence.small_bombs_spawned < timing.small_count &&
               sequence.elapsed >= timing.small_delay(sequence.small_bombs_spawned)) {
            auto const point{
                hull_points[sequence.small_bombs_spawned % UE_ARRAY_COUNT(hull_points)]};
            auto const local_position{bounds.Origin + bounds.BoxExtent * point};
            bombs_.spawn_bomb(transform.TransformPosition(local_position),
                              to_unreal(settings_->small_death_bomb));
            ++sequence.small_bombs_spawned;
        }

        if (sequence.elapsed >= timing.main_delay()) {
            auto finale{to_unreal(settings_->main_death_bomb)};
            auto const world_extent{bounds.BoxExtent * transform.GetScale3D().GetAbs()};
            finale.radius =
                FMath::Max(finale.radius, static_cast<float>(4.0 * world_extent.GetMax()));
            bombs_.spawn_bomb(transform.TransformPosition(bounds.Origin), finale);
            dying_hulls_.RemoveInstance(index);
            death_sequences_.RemoveAtSwap(index);
        }
    }
}

void FCapitalPresentation::validate_array_sizes(int32 count) const {
    fatal_if_nums_not_equal({
        {count, TEXT("count")},
        {instances->GetNumInstances(), TEXT("instances->GetNumInstances()")},
    });
}

} // namespace ioj
