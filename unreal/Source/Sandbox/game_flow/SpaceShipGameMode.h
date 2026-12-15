// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "Sandbox/game_flow/SandboxGameMode.h"

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "SpaceShipGameMode.generated.h"

class APlayerController;

namespace ioj {
UCLASS()
class SANDBOX_API ASpaceShipGameMode : public ASandboxGameMode {
    GENERATED_BODY()
  public:
    ASpaceShipGameMode();
  protected:
    void InitializeHUDForPlayer_Implementation(APlayerController*) override;
    void StartPlay() override;
    void BeginPlay() override;
};

} // namespace ioj
