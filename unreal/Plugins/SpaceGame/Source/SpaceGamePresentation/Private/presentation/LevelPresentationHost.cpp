#include <SpaceGamePresentation/presentation/LevelPresentationHost.h>

#include <SpaceGameRendering/SparkRendererComponent.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <SandboxCore/TraceScope.h>
#include <SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <SandboxISMCComponent.h>
#include <SceneView.h>
#include <SceneViewExtension.h>

namespace ioj {
class FExplosionGlareViewExtension final : public FWorldSceneViewExtension {
  public:
    FExplosionGlareViewExtension(FAutoRegister const& registration,
                                 UEnergyBombRendererComponent& bombs)
        : FWorldSceneViewExtension{registration, bombs.GetWorld()}
        , bombs_{&bombs} {}

    void SetupView(FSceneViewFamily& family, FSceneView& view) override {
        auto const* bombs{bombs_.Get()};
        if (!bombs || !view.bIsGameView) {
            return;
        }

        auto const glare{bombs->glare_for_view(view.ViewLocation, view.GetViewDirection())};
        if (glare <= 0.f) {
            return;
        }

        // Composite the existing camera fade over the glare in the scene colour grade.
        auto& overlay{view.OverlayColor};
        auto const glare_weight{(1.f - overlay.A) * glare};
        auto const opacity{overlay.A + glare_weight};
        FLinearColor const veil{0.78f, 0.88f, 1.f};
        overlay = (overlay * overlay.A + veil * glare_weight) / opacity;
        overlay.A = opacity;
    }

  private:
    TWeakObjectPtr<UEnergyBombRendererComponent> bombs_;
};

auto FLevelPresentationComponents::is_valid() const -> bool {
    return IsValid(lasers) && IsValid(beams) && IsValid(bombs) && IsValid(capital_ships) &&
           IsValid(dying_capital_ships) && IsValid(fighters) && IsValid(repair_craft) &&
           IsValid(turrets) && IsValid(spinners) && IsValid(sparks) && IsValid(soft_targets) &&
           IsValid(collision_grid) && world_meshes.Num() == static_cast<int32>(EWorldMesh::Count) &&
           !world_meshes.ContainsByPredicate([](auto const& mesh) { return !IsValid(mesh.Get()); });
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

    auto const& sparks{config.presentation.sparks};
    components_.sparks->initialise({
        .capacity = sparks.capacity,
        .maximum_draw_distance = sparks.maximum_draw_distance,
        .acceleration = Vector3f{sparks.acceleration},
        .minimum_thickness_pixels = sparks.minimum_thickness_pixels,
        .maximum_thickness_pixels = sparks.maximum_thickness_pixels,
        .maximum_length_pixels = sparks.maximum_length_pixels,
    });
    explosion_glare_ =
        FSceneViewExtensions::NewExtension<FExplosionGlareViewExtension>(*components_.bombs);
    presentation_.Emplace(components_, MoveTemp(config), MoveTemp(player), frame, audio);
    components_.collision_grid->set_static_bounds(static_bounds);
    components_.collision_grid->update_entity_bounds(frame.entity_bounds);
    hud_manager_.initialise(frame.agents,
                            frame.entity_counts,
                            frame.player,
                            radii,
                            presentation_->config,
                            components_.soft_targets);
}

void FLevelPresentationHost::reset() {
    explosion_glare_.Reset();
    hud_manager_.deactivate();
    presentation_.Reset();

    check(components_.is_valid());
    components_.collision_grid->clear();
    components_.lasers->clear_instances();
    components_.fighters->clear_instances();
    components_.sparks->clear_sparks();
    components_.bombs->clear_bombs();
    for (auto const& mesh : components_.world_meshes) {
        mesh->ClearInstances();
    }
    for (auto* const component : {components_.beams,
                                  components_.capital_ships,
                                  components_.dying_capital_ships,
                                  components_.turrets,
                                  components_.repair_craft,
                                  components_.spinners,
                                  components_.soft_targets}) {
        component->ClearInstances();
    }
}

void FLevelPresentationHost::tick(double const dt, presentation::LevelFrame const& frame) {
    if (!presentation_.IsSet()) {
        return;
    }

    SANDBOX_TRACE_SCOPE("UE presentation");
    {
        SANDBOX_TRACE_SCOPE("UE collision display");
        components_.collision_grid->update_entity_bounds(frame.entity_bounds);
    }
    {
        SANDBOX_TRACE_SCOPE("UE HUD");
        hud_manager_.advance(dt, frame.agents, frame.entity_counts, frame.player);
    }
    presentation_->tick(static_cast<float>(dt), frame);
}

} // namespace ioj
