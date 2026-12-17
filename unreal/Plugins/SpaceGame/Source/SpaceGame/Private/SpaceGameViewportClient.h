#pragma once

#include <Engine/GameViewportClient.h>

#include "SpaceGameViewportClient.generated.h"

struct ImDrawData;
class UTexture2D;
class UTextureRenderTarget2D;

UCLASS()
class USpaceGameViewportClient : public UGameViewportClient {
    GENERATED_BODY()
  public:
    void submit_menu(ImDrawData const* data);
    auto CaptureMouseOnLaunch() -> bool override;
    void Draw(FViewport* viewport, FCanvas* canvas) override;

  private:
    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> output_;

    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> menu_atlas_;

    ImDrawData const* menu_draw_data_{};
};
