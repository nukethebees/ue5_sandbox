#pragma once

#include <ioj/host/menu_frame.h>

#include <Engine/EngineTypes.h>
#include <Engine/GameViewportClient.h>

#include "SpaceGameViewportClient.generated.h"

class UTexture2D;
class UTextureRenderTarget2D;

UCLASS()
class USpaceGameViewportClient : public UGameViewportClient {
    GENERATED_BODY()
  public:
    void submit_menu(ioj::host::MenuFrame const& frame);
    void Draw(FViewport* viewport, FCanvas* canvas) override;

  private:
    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> output_;

    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> menu_atlas_;
    TArray<FCanvasUVTri> menu_triangles_;
};
