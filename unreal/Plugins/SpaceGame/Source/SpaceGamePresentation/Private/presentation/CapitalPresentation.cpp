#include "SpaceGamePresentation/presentation/CapitalPresentation.h"

#include "ExplosionEffectConversion.h"
#include <ioj/column_math.h>
#include <SpaceGamePresentation/entities/TestBatchActorCore.h>
#include <SpaceGamePresentation/entities/TestTeamConversion.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <sandbox/profiling/scope.h>
#include <SandboxCore/array_checks.h>
#include <SandboxCoreEngine/RotatorConversion.h>
#include <SandboxCoreEngine/uobject_utils.h>
#include <SandboxCoreEngine/VectorConversion.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <Components/SceneComponent.h>
#include <Engine/StaticMesh.h>

namespace ioj {
FCapitalPresentation::FCapitalPresentation(UInstancedStaticMeshComponent& component,
                                           UInstancedStaticMeshComponent& dying_hulls,
                                           UExplosionEffectRendererComponent& explosions,
                                           FTeamColours const& team_colours)
    : instances{&component}
    , dying_hulls_{dying_hulls}
    , explosions_{explosions}
    , team_colours_{team_colours} {}

void
    FCapitalPresentation::set_actor_config(FCapitalShipConfig const* new_config,
                                           settings::CapitalPresentation const& settings) noexcept {
    actor_config = new_config;
    settings_ = &settings;
}

void FCapitalPresentation::clear_runtime_state_presentation() {
    instances->ClearInstances();
    dying_hulls_.ClearInstances();
    pending_explosions_.Reset();
    due_explosions_.Reset();
    death_clock_ = 0.0;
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
    });

    configure_ismc();
    add_initial_visual_instances(entities, rotations);
    validate_array_sizes(static_cast<int32>(entities.num()));
}

void FCapitalPresentation::update_visual_data(presentation::InstanceChanges const& changes) {
    SANDBOX_PROFILE_SCOPE("FCapitalPresentation::update_visual_data");
    if (changes.kinds.empty()) {
        return;
    }

    auto const count{changes.kinds.size()};
    for (std::uint32_t row{}; row < count; ++row) {
        if (changes.kinds[row] == sim::EntityFrameChangeKind::RemoveSwap) {
            start_death_sequence(changes.indices[row]);
            instances->RemoveInstance(changes.indices[row]);
        } else {
            FTransform const transform{FRotator{to_unreal(changes.rotations[row])},
                                       FVector{to_unreal(changes.locations[row])}};
            auto const index{instances->AddInstance(transform, is_world_space)};
            check(index == static_cast<int32>(changes.indices[row]));
            auto const colour{team_colours_[to_unreal(changes.teams[row])]};
            float const rgb[]{colour.R, colour.G, colour.B};
            instances->SetCustomData(index, rgb, false);
        }
    }
    instances->MarkRenderStateDirty();
}

void FCapitalPresentation::configure_ismc() {
    batch::FIsmcConfig const config{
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

    TArray<float> custom_data;
    custom_data.SetNumUninitialized(n_to_add * n_custom_ismc_floats, EAllowShrinking::No);
    auto const teams{entities.teams};

    for (int32 i{0}; i < n_to_add; ++i) {
        auto const base{i * n_custom_ismc_floats};
        auto const& colour{team_colours_[to_unreal(teams[i])]};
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
    auto const dying_id{dying_hulls_.AddInstanceById(world_transform, true)};
    auto const rgb{MakeArrayView(instances->PerInstanceSMCustomData)
                       .Slice(live_index * n_custom_ismc_floats, n_custom_ismc_floats)};
    dying_hulls_.SetCustomDataById(dying_id, rgb);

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
    auto const burst_count{settings_->n_small_explosions};
    auto const interval{settings_->time_between_explosions};
    auto const finale_time{burst_count > 0 ? interval * static_cast<float>(burst_count - 1) +
                                                 settings_->large_explosion_delay
                                           : 0.f};
    auto const bounds{actor_config->mesh->GetBounds()};
    auto const burst{to_unreal(settings_->small_death_explosion)};
    for (int32 index{}; index < burst_count; ++index) {
        auto const point{hull_points[index % UE_ARRAY_COUNT(hull_points)]};
        auto const location{
            world_transform.TransformPosition(bounds.Origin + bounds.BoxExtent * point)};
        pending_explosions_.HeapPush(FPendingExplosion{
            death_clock_ + interval * static_cast<float>(index), {FVector3f{location}, burst}});
    }

    auto finale{to_unreal(settings_->main_death_explosion)};
    auto const world_extent{bounds.BoxExtent * world_transform.GetScale3D().GetAbs()};
    finale.radius = FMath::Max(finale.radius, static_cast<float>(4.0 * world_extent.GetMax()));
    pending_explosions_.HeapPush(
        FPendingExplosion{death_clock_ + finale_time,
                          {FVector3f{world_transform.TransformPosition(bounds.Origin)}, finale},
                          dying_id});
}

void FCapitalPresentation::advance_death_clock(float dt) {
    death_clock_ += dt;
}

void FCapitalPresentation::publish_due_explosions() {
    while (!pending_explosions_.IsEmpty() && pending_explosions_.HeapTop().due <= death_clock_) {
        FPendingExplosion entry;
        pending_explosions_.HeapPop(entry, EAllowShrinking::No);
        due_explosions_.Add(entry.spawn);
        if (entry.hull.IsValid()) {
            dying_hulls_.RemoveInstanceById(entry.hull);
        }
    }

    explosions_.spawn_explosions(due_explosions_);
    due_explosions_.Reset();
}

void FCapitalPresentation::validate_array_sizes(int32 count) const {
    fatal_if_nums_not_equal({
        {count, TEXT("count")},
        {instances->GetNumInstances(), TEXT("instances->GetNumInstances()")},
    });
}

} // namespace ioj
