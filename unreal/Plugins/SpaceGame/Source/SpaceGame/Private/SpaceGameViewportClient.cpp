#include "SpaceGameViewportClient.h"

#include <SpaceGame/simulation/TestBatchOrchestrator.h>

#include <Engine/TextureRenderTarget2D.h>
#include <EngineUtils.h>

void USpaceGameViewportClient::Draw(FViewport* viewport, FCanvas* canvas) {
    Super::Draw(viewport, canvas);

    auto* const world{GetWorld()};
    if (world && canvas) {
        for (TActorIterator<ioj::ATestBatchOrchestrator> actor{world}; actor; ++actor) {
            actor->draw_overlay(*canvas, output_);
            break;
        }
    }
}
