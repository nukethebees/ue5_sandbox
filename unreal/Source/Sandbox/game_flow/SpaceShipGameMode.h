#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "SpaceShipGameMode.generated.h"

class APlayerController;

namespace ioj {
UCLASS()
class SANDBOX_API ASpaceShipGameMode : public AGameModeBase {
    GENERATED_BODY()
  public:
    ASpaceShipGameMode();
  protected:
    void InitializeHUDForPlayer_Implementation(APlayerController*) override;
    void StartPlay() override;
};

} // namespace ioj
