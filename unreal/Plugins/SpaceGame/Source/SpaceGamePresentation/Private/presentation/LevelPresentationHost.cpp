#include <SpaceGamePresentation/presentation/LevelPresentationHost.h>

#include <SpaceGameRendering/SparkRendererComponent.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <sandbox/profiling/scope.h>
#include <SandboxCoreEngine/VectorConversion.h>
#include <SandboxShaders/ExplosionEffect/ExplosionEffectRendererComponent.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <Engine/StaticMesh.h>
#include <SandboxISMCComponent.h>

namespace ioj {
namespace {
void update_instances(UInstancedStaticMeshComponent& component,
                      presentation::vectors3f::ConstView locations,
                      presentation::vectors3f::ConstView directions = {}) {
    auto const count{static_cast<int32>(locations.num())};
    bool const stationary{directions.num() == 0};
    if (!component.GetStaticMesh() || (stationary && component.GetInstanceCount() == count)) {
        return;
    }
    TArray<FTransform> transforms;
    transforms.Reserve(count);
    for (int32 i{}; i < count; ++i) {
        auto const index{static_cast<std::size_t>(i)};
        auto const rotation{stationary ? FQuat::Identity
                                       : FVector{to_unreal(directions[index])}.ToOrientationQuat()};
        transforms.Emplace(rotation, FVector{to_unreal(locations[index])});
    }
    if (component.GetInstanceCount() == count) {
        component.BatchUpdateInstancesTransforms(0, transforms, true, true, true);
    } else {
        component.ClearInstances();
        component.AddInstances(transforms, false, true, false);
    }
}
}
auto FLevelPresentationComponents::is_valid() const -> bool {
    return IsValid(lasers) && IsValid(capital_ships) && IsValid(fighters) && IsValid(turrets) &&
           IsValid(sparks) && IsValid(explosions) && IsValid(soft_targets) &&
           IsValid(collision_grid) && IsValid(mines) && IsValid(missiles);
}

void FLevelPresentationHost::bind_components(FLevelPresentationComponents const components) {
    check(!presentation_.IsSet());
    check(components.is_valid());
    components_ = components;
}

void FLevelPresentationHost::configure_collision_grid(
    TOptional<FCollisionGridVisualizationSettings> settings) {
    if (!IsValid(components_.collision_grid)) {
        UE_LOG(LogSandbox,
               Error,
               TEXT("Cannot configure collision visualization: component is invalid"));
        return;
    }
    components_.collision_grid->configure(MoveTemp(settings));
}

void FLevelPresentationHost::initialise(FLevelVisualConfig config,
                                        TOptional<FPlayerPresentationResources> player,
                                        FGameAudioFacade audio,
                                        presentation::world_aabbs::ConstView static_bounds,
                                        sim::EntityTypeRadii const& radii,
                                        presentation::LevelFrame const& frame) {
    check(!presentation_.IsSet());
    check(components_.is_valid());

    components_.mines->SetStaticMesh(config.mine_mesh);
    components_.missiles->SetStaticMesh(config.missile_mesh);
    if (!IsValid(config.mine_mesh) || !IsValid(config.missile_mesh)) {
        UE_LOG(LogSandbox,
               Warning,
               TEXT("Missing mine or missile mesh. Skipping unavailable visuals."));
    }
    update_instances(*components_.mines, frame.mine_locations);
    update_instances(*components_.missiles, frame.missile_locations, frame.missile_directions);
    components_.sparks->initialise(config.presentation.gpu_sparks);
    presentation_.Emplace(components_, MoveTemp(config), MoveTemp(player), frame, audio);
    components_.collision_grid->set_static_bounds(static_bounds);
    components_.collision_grid->update_entity_bounds(frame.entity_bounds);
    hud_manager_.initialise(frame.agents,
                            frame.hud,
                            frame.player,
                            radii,
                            presentation_->config,
                            components_.soft_targets);
}

void FLevelPresentationHost::reset() {
    hud_manager_.deactivate();
    presentation_.Reset();

    check(components_.is_valid());
    components_.collision_grid->clear();
    components_.lasers->clear_instances();
    components_.fighters->clear_instances();
    components_.mines->ClearInstances();
    components_.missiles->ClearInstances();
    components_.sparks->clear_sparks();
    components_.explosions->clear_explosions();
    for (auto* const component :
         {components_.capital_ships, components_.turrets, components_.soft_targets}) {
        component->ClearInstances();
    }
}

void FLevelPresentationHost::tick(double const dt, presentation::LevelFrame const& frame) {
    SANDBOX_PROFILE_SCOPE("FLevelPresentationHost::tick");
    if (!presentation_.IsSet()) {
        return;
    }

    components_.collision_grid->update_entity_bounds(frame.entity_bounds);
    hud_manager_.advance(dt, frame.agents, frame.hud, frame.player);
    if (!frame.events.ticks.empty()) {
        update_instances(*components_.mines, frame.mine_locations);
        update_instances(*components_.missiles, frame.missile_locations, frame.missile_directions);
    }
    presentation_->tick(frame);
}

} // namespace ioj
