#include <SpaceGamePresentation/presentation/PlayerPresentation.h>

#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <sandbox/profiling/scope.h>
#include <SandboxCore/SrgbColourConversion.h>
#include <SandboxCoreEngine/TransformConversion.h>
#include <SandboxShaders/SpaceDust/SpaceDustComponent.h>

#include <Components/SceneComponent.h>
#include <Components/StaticMeshComponent.h>
#include <DrawDebugHelpers.h>
#include <NiagaraComponent.h>

namespace ioj {
FPlayerPresentation::FPlayerPresentation(FPlayerPresentationResources resources,
                                         settings::PlayerPresentation const& settings,
                                         presentation::PlayerFrame const& state)
    : resources_{MoveTemp(resources)} {
    if (!resources_.pulse.IsValid() || !resources_.engine.IsValid() || !resources_.mesh.IsValid() ||
        !resources_.space_dust.IsValid()) {
        UE_LOG(LogSandbox, Error, TEXT("Player visual resources are incomplete"));
        return;
    }
    FLinearColor const colour{to_unreal(settings.engine_colour)};
    resources_.pulse->SetColorParameter(TEXT("colour"), colour);
    resources_.pulse->SetFloatParameter(TEXT("ring_colour_intensity"),
                                        settings.boost_effect_colour_intensity);
    resources_.pulse->SetFloatParameter(TEXT("sparks_colour_intensity"),
                                        settings.boost_effect_colour_intensity);
    resources_.engine->SetColorParameter(TEXT("colour"), colour);
    resources_.engine->SetFloatParameter(TEXT("sparks_colour_intensity"),
                                         settings.boost_effect_colour_intensity);
    resources_.space_dust->apply_settings(settings.space_dust);
    tick(state, {});
}
void FPlayerPresentation::tick(presentation::PlayerFrame const& state,
                               std::span<sim::player::PlayerEventKind const> events) {
    SANDBOX_PROFILE_SCOPE("FPlayerPresentation::tick");
    auto const action{state.boost_brake_state};
    if (!resources_.root.IsValid() || !resources_.mesh.IsValid() || !resources_.pulse.IsValid() ||
        !resources_.engine.IsValid() || !resources_.space_dust.IsValid()) {
        return;
    }
    resources_.root->SetWorldTransform(
        to_unreal(state.transform), false, nullptr, ETeleportType::TeleportPhysics);
    resources_.mesh->SetRelativeTransform(to_unreal(state.body_transform));
    FVector const velocity{to_unreal(state.velocity)};
    resources_.engine->SetVectorParameter(TEXT("ship_velocity"), velocity);
    resources_.space_dust->update_motion(velocity);
    for (auto const event : events) {
        if (event == sim::player::PlayerEventKind::BoostStarted) {
            resources_.pulse->Activate();
            break;
        }
    }
    if (boost_brake_state_ != action) {
        if (action == sim::player::BoostBrakeState::Boost) {
            resources_.engine->Activate();
        } else {
            resources_.engine->Deactivate();
        }
        boost_brake_state_ = action;
    }
#if WITH_EDITORONLY_DATA
    auto* const world{resources_.root->GetWorld()};
    auto draw_direction = [world](FTransform const& transform, float distance) {
        auto const start{transform.GetLocation()};
        auto const end{start + transform.GetUnitAxis(EAxis::X) * distance};
        DrawDebugLine(world, start, end, FColor::Green, false, 0.f, 0, 10.f);
        return end;
    };
    if (resources_.debug_forward_socket_direction) {
        draw_direction(to_unreal(state.middle_socket), 5000.f);
    }
    if (resources_.debug_forward_direction) {
        draw_direction(to_unreal(state.transform), 5000.f);
    }
#endif
}

} // namespace ioj
