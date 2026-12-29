#include "SpaceShipGameMode.h"

#include <SpaceGame/presentation/LevelPresentationActor.h>
#include <SpaceGame/UnrealToIojMessages.h>

#include <Engine/World.h>
#include <GameFramework/PlayerController.h>

namespace ioj {
ASpaceShipGameMode::ASpaceShipGameMode() {
    PlayerControllerClass = APlayerController::StaticClass();
    DefaultPawnClass = nullptr;
    HUDClass = nullptr;
    PrimaryActorTick.bCanEverTick = false;
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void ASpaceShipGameMode::InitializeHUDForPlayer_Implementation(APlayerController*) {}

void ASpaceShipGameMode::StartPlay() {
    Super::StartPlay();
#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
    auto* const actor{GetWorld()->SpawnActor<ALevelPresentationActor>(
        ALevelPresentationActor::StaticClass(), FTransform::Identity)};
    if (!IsValid(actor)) {
        unreal_to_ioj_messages().level_initialized("Failed to spawn the level presentation actor");
        return;
    }

    actor->report_world_ready();
#endif
}

} // namespace ioj
