#include "SpaceGamePresentation/presentation/CapitalPresentation.h"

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
                                           FTeamColours const& team_colours)
    : instances{&component}
    , team_colours_{team_colours} {}

void FCapitalPresentation::set_actor_config(FCapitalShipConfig const* new_config) noexcept {
    actor_config = new_config;
}

void FCapitalPresentation::clear_runtime_state_presentation() {
    instances->ClearInstances();
    instance_ids_.Reset();
}

void FCapitalPresentation::begin_play_presentation(
    presentation::AgentDisplayBatch const& entities,
    presentation::quaternion4fs::ConstView rotations) {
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
        auto const id{changes.ids[row].raw_value()};
        if (changes.kinds[row] == sim::EntityFrameChangeKind::Remove) {
            instances->RemoveInstanceById(instance_ids_.FindAndRemoveChecked(id));
        } else {
            FTransform const transform{FQuat{to_unreal(changes.rotations[row])},
                                       FVector{to_unreal(changes.locations[row])}};
            auto const instance{instances->AddInstanceById(transform, is_world_space)};
            instance_ids_.Add(id, instance);
            auto const colour{team_colours_[to_unreal(changes.teams[row])]};
            float const rgb[]{colour.R, colour.G, colour.B};
            instances->SetCustomDataById(instance, rgb);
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
}

void FCapitalPresentation::add_initial_visual_instances(
    presentation::AgentDisplayBatch const& entities,
    presentation::quaternion4fs::ConstView rotations) {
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
    for (int32 index{}; index < n_to_add; ++index) {
        transforms.Emplace(FQuat{to_unreal(rotations[index])},
                           FVector{to_unreal(locations[index])});
    }
    constexpr bool update_navigation{false};
    auto const added{instances->AddInstancesById(transforms, is_world_space, update_navigation)};
    instances->SetCustomDataById(added, custom_data);
    for (int32 i{}; i < n_to_add; ++i) {
        instance_ids_.Add(entities.ids[i].raw_value(), added[i]);
    }
    instances->MarkRenderStateDirty();
}

void FCapitalPresentation::validate_array_sizes(int32 count) const {
    fatal_if_nums_not_equal({
        {count, TEXT("count")},
        {instances->GetNumInstances(), TEXT("instances->GetNumInstances()")},
    });
}

} // namespace ioj
