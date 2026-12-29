#include "SpaceGameViewportClient.h"

#include <SpaceGame/presentation/LevelPresentationActor.h>
#include <SpaceGameRendering/MenuRenderer.h>

#include <CanvasTypes.h>
#include <CoreGlobals.h>
#include <Engine/Texture2D.h>
#include <Engine/TextureRenderTarget2D.h>
#include <EngineUtils.h>

void USpaceGameViewportClient::submit_menu(ImDrawData const* data) {
    menu_draw_data_ = data;
    if (data && !menu_atlas_) {
        menu_atlas_ = ioj::create_menu_atlas(*data);
    }
}

auto USpaceGameViewportClient::CaptureMouseOnLaunch() -> bool {
    return !GUELibraryOverrideSettings.bIsEmbedded && Super::CaptureMouseOnLaunch();
}

void USpaceGameViewportClient::Draw(FViewport* viewport, FCanvas* canvas) {
    Super::Draw(viewport, canvas);

    auto* const world{GetWorld()};
    if (world && canvas) {
        for (TActorIterator<ioj::ALevelPresentationActor> actor{world}; actor; ++actor) {
            actor->draw_overlay(*canvas, output_);
            break;
        }
    }

    if (canvas && menu_draw_data_ && menu_atlas_) {
        ioj::draw_menu(*canvas, *menu_draw_data_, *menu_atlas_);
    }
}
