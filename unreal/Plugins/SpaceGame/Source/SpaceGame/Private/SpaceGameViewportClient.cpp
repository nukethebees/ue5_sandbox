#include "SpaceGameViewportClient.h"

#include <SpaceGame/simulation/TestBatchOrchestrator.h>

#include <CanvasItem.h>
#include <CanvasTypes.h>
#include <Engine/Texture2D.h>
#include <Engine/TextureRenderTarget2D.h>
#include <EngineUtils.h>
#include <TextureResource.h>

namespace {
void copy_vertex(ioj::host::MenuVertex const& vertex,
                 FVector2D& position,
                 FVector2D& uv,
                 FLinearColor& colour) {
    position = {vertex.x, vertex.y};
    uv = {vertex.u, vertex.v};
    auto const& rgba{vertex.rgba};
    colour = FLinearColor::FromSRGBColor(FColor{rgba[0], rgba[1], rgba[2], rgba[3]});
}
}

void USpaceGameViewportClient::submit_menu(ioj::host::MenuFrame const& frame) {
    menu_triangles_.Reset(static_cast<int32>(frame.triangles.size()));
    if (frame.triangles.empty()) {
        return;
    }

    if (!menu_atlas_) {
        TConstArrayView64<uint8> const pixels{frame.atlas_rgba.data(),
                                              static_cast<int64>(frame.atlas_rgba.size())};
        menu_atlas_ = UTexture2D::CreateTransient(
            frame.atlas_width, frame.atlas_height, PF_R8G8B8A8, NAME_None, pixels);
        menu_atlas_->SRGB = false;
        menu_atlas_->Filter = TF_Bilinear;
        menu_atlas_->UpdateResource();
    }

    for (auto const& triangle : frame.triangles) {
        auto& output{menu_triangles_.AddDefaulted_GetRef()};
        copy_vertex(triangle[0], output.V0_Pos, output.V0_UV, output.V0_Color);
        copy_vertex(triangle[1], output.V1_Pos, output.V1_UV, output.V1_Color);
        copy_vertex(triangle[2], output.V2_Pos, output.V2_UV, output.V2_Color);
    }
}

void USpaceGameViewportClient::Draw(FViewport* viewport, FCanvas* canvas) {
    Super::Draw(viewport, canvas);

    auto* const world{GetWorld()};
    if (world && canvas) {
        for (TActorIterator<ioj::ATestBatchOrchestrator> actor{world}; actor; ++actor) {
            actor->draw_overlay(*canvas, output_);
            break;
        }
    }

    if (canvas && !menu_triangles_.IsEmpty() && menu_atlas_->GetResource()) {
        FCanvasTriangleItem item{menu_triangles_, menu_atlas_->GetResource()};
        item.BlendMode = SE_BLEND_Translucent;
        canvas->DrawItem(item);
    }
}
