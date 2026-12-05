#include "SpaceGamePresentation/presentation/SpinnerPresentation.h"

#include "InstanceOrientation.h"
#include <ioj/column_math.h>
#include <SpaceGamePresentation/entities/TestBatchActorCore.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <SandboxCore/array_checks.h>
#include <SandboxCoreEngine/uobject_utils.h>
#include <SandboxCoreEngine/VectorConversion.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <Components/SceneComponent.h>
#include <Engine/StaticMesh.h>

namespace ioj {
FSpinnerPresentation::FSpinnerPresentation(UInstancedStaticMeshComponent& component)
    : instances{&component} {}

void FSpinnerPresentation::set_actor_config(FTubeSpinnerConfig const* const new_config) noexcept {
    actor_config = new_config;
}

void FSpinnerPresentation::clear_runtime_state_presentation() {
    instances->ClearInstances();
    ismc_transforms.Reset();
}

void FSpinnerPresentation::begin_play_presentation(
    presentation::vectors3f::ConstView locations,
    presentation::QuaternionColumns const& orientations) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FSpinnerPresentation::begin_play_presentation);
    if (!actor_config) {
        UE_LOG(LogSandbox, Fatal, TEXT("FSpinnerPresentation actor_config is nullptr."));
    }
    fatal_if_uobject_ptrs_invalid({
        SANDBOX_NAMED_UOBJECT_PTR(instances),
        SANDBOX_NAMED_UOBJECT_PTR(actor_config->mesh.Get()),
    });

    configure_ismc();
    update_ismc_transforms(locations, orientations);
    if (!ismc_transforms.IsEmpty()) {
        instances->AddInstances(ismc_transforms, false, is_world_space, false);
    }
    validate_array_sizes(static_cast<int32>(locations.num()));
}

void FSpinnerPresentation::update_visual_data(presentation::vectors3f::ConstView locations,
                                              presentation::QuaternionColumns const& orientations) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FSpinnerPresentation::update_visual_data);
    update_ismc(locations, orientations);
}

void FSpinnerPresentation::commit_visual_data() {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FSpinnerPresentation::commit_visual_data);
    instances->MarkRenderStateDirty();
}

void FSpinnerPresentation::configure_ismc() {
    batch::configure_ismc(*instances, {.mesh = actor_config->mesh.Get()});
}

void FSpinnerPresentation::update_ismc_transforms(
    presentation::vectors3f::ConstView locations,
    presentation::QuaternionColumns const& orientations) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FSpinnerPresentation::update_ismc_transforms);

    auto const n{static_cast<int32>(locations.num())};
    ismc_transforms.Reset();
    ismc_transforms.AddUninitialized(n);

    for (int32 i{0}; i < n; ++i) {
        ismc_transforms[i] = FTransform{
            instance_orientation(orientations, i),
            FVector{to_unreal(locations[i])},
        };
    }
}

void FSpinnerPresentation::update_ismc(presentation::vectors3f::ConstView locations,
                                       presentation::QuaternionColumns const& orientations) {
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::FSpinnerPresentation::update_ismc);

    update_ismc_transforms(locations, orientations);
    auto const previous_count{instances->GetNumInstances()};
    auto const count{ismc_transforms.Num()};
    check(count >= previous_count);
    for (auto index{previous_count}; index < count; ++index) {
        instances->AddInstance(ismc_transforms[index], is_world_space);
    }

    constexpr bool mark_render_state_dirty{false};
    constexpr bool teleport{false};
    instances->BatchUpdateInstancesTransforms(
        0, ismc_transforms, is_world_space, mark_render_state_dirty, teleport);
}

void FSpinnerPresentation::validate_array_sizes(int32 count) const {
    fatal_if_nums_not_equal({
        {count, TEXT("count")},
        {ismc_transforms.Num(), TEXT("ismc_transforms")},
        {instances->GetNumInstances(), TEXT("instances->GetNumInstances()")},
    });
}

} // namespace ioj
