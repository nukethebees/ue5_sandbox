#pragma once

#include <Engine/GameViewportClient.h>

#include "SpaceGameViewportClient.generated.h"

class UTextureRenderTarget2D;

UCLASS()
class USpaceGameViewportClient : public UGameViewportClient {
    GENERATED_BODY()
  public:
    void Draw(FViewport* viewport, FCanvas* canvas) override;

  private:
    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> output_;
};
