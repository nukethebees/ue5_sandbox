#pragma once
#include <ioj/vector.h>
#include <SpaceGamePresentation/presentation/PlayerPresentation.h>

#include <CoreMinimal.h>
#include <GameFramework/Pawn.h>

#include <optional>

#include "TestSpaceShip.generated.h"

class UCameraComponent;
class UNiagaraComponent;
class UStaticMeshComponent;

namespace ioj {
class USpaceDustComponent;

UCLASS()
class SPACEGAME_API ATestSpaceShip : public APawn {
    GENERATED_BODY()
  public:
    ATestSpaceShip();
    void present_player(Vector3f velocity);
    void clear_player_frame();
    auto get_presentation_resources() const -> FPlayerPresentationResources;

#if !UE_BUILD_SHIPPING
    void apply_space_dust_debug_preset(FStringView preset);
#endif

  private:
    auto GetVelocity() const -> FVector override;
    void configure_ship_mesh();

    UPROPERTY(EditAnywhere, Category = "Sandbox", meta = (AllowPrivateAccess))
    UCameraComponent* camera{nullptr};
    UPROPERTY(VisibleAnywhere, Category = "Sandbox|Presentation", meta = (AllowPrivateAccess))
    USpaceDustComponent* space_dust{nullptr};
    UPROPERTY(EditAnywhere, Category = "Sandbox", meta = (AllowPrivateAccess))
    UStaticMeshComponent* ship_mesh{nullptr};
    UPROPERTY(EditAnywhere, Category = "Sandbox|Niagara", meta = (AllowPrivateAccess))
    UNiagaraComponent* boost_pulse{nullptr};
    UPROPERTY(EditAnywhere, Category = "Sandbox|Niagara", meta = (AllowPrivateAccess))
    UNiagaraComponent* boost_engine_effect{nullptr};

    std::optional<FVector> velocity_;
};

} // namespace ioj
