#include "SpaceGameRendering/MenuRenderer.h"

#include <CanvasRender.h>
#include <CanvasTypes.h>
#include <Engine/Texture2D.h>
#include <GlobalShader.h>
#include <imgui.h>
#include <PipelineStateCache.h>
#include <RenderUtils.h>
#include <RHIGlobals.h>
#include <RHIResourceUtils.h>
#include <RHIStaticStates.h>
#include <ShaderParameterStruct.h>
#include <TextureResource.h>
#include <UnrealClient.h>

#include <cstddef>

namespace ioj {
namespace menu_rendering {
static_assert(sizeof(ImDrawIdx) == 2);
static_assert(sizeof(ImDrawVert) == 20 && offsetof(ImDrawVert, pos) == 0 &&
              offsetof(ImDrawVert, uv) == 8 && offsetof(ImDrawVert, col) == 16);
static_assert(IM_COL32_R_SHIFT == 0 && IM_COL32_G_SHIFT == 8 && IM_COL32_B_SHIFT == 16 &&
              IM_COL32_A_SHIFT == 24);

class FMenuVS final : public FGlobalShader {
  public:
    DECLARE_GLOBAL_SHADER(FMenuVS);
    SHADER_USE_PARAMETER_STRUCT(FMenuVS, FGlobalShader);

    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
    SHADER_PARAMETER(FMatrix44f, MenuTransform)
    END_SHADER_PARAMETER_STRUCT()
};

class FMenuPS final : public FGlobalShader {
  public:
    DECLARE_GLOBAL_SHADER(FMenuPS);
    SHADER_USE_PARAMETER_STRUCT(FMenuPS, FGlobalShader);

    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
    SHADER_PARAMETER_TEXTURE(Texture2D, MenuAtlas)
    SHADER_PARAMETER_SAMPLER(SamplerState, MenuSampler)
    SHADER_PARAMETER(float, MenuGamma)
    END_SHADER_PARAMETER_STRUCT()
};

IMPLEMENT_GLOBAL_SHADER(FMenuVS, "/Plugin/SpaceGame/Private/Menu.usf", "menu_vs", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FMenuPS, "/Plugin/SpaceGame/Private/Menu.usf", "menu_ps", SF_Pixel);

void bind_pipeline(FRHICommandList& command_list,
                   FTextureResource const& atlas,
                   FMatrix44f const& transform,
                   float gamma) {
    constexpr uint16 stride{sizeof(ImDrawVert)};
    FVertexDeclarationElementList const elements{
        {0, offsetof(ImDrawVert, pos), VET_Float2, 0, stride},
        {0, offsetof(ImDrawVert, uv), VET_Float2, 1, stride},
        {0, offsetof(ImDrawVert, col), VET_UByte4N, 2, stride},
    };

    auto* const shaders{GetGlobalShaderMap(GMaxRHIFeatureLevel)};
    TShaderMapRef<FMenuVS> const vs{shaders};
    TShaderMapRef<FMenuPS> const ps{shaders};
    FGraphicsPipelineStateInitializer pipeline;
    command_list.ApplyCachedRenderTargets(pipeline);
    pipeline.BlendState = TStaticBlendState<CW_RGB,
                                            BO_Add,
                                            BF_SourceAlpha,
                                            BF_InverseSourceAlpha,
                                            BO_Add,
                                            BF_Zero,
                                            BF_One>::GetRHI();
    pipeline.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
    pipeline.DepthStencilState = TStaticDepthStencilState<false, CF_Always>::GetRHI();
    pipeline.BoundShaderState.VertexDeclarationRHI =
        PipelineStateCache::GetOrCreateVertexDeclaration(elements);
    pipeline.BoundShaderState.VertexShaderRHI = vs.GetVertexShader();
    pipeline.BoundShaderState.PixelShaderRHI = ps.GetPixelShader();
    pipeline.PrimitiveType = PT_TriangleList;
    SetGraphicsPipelineState(command_list, pipeline, 0);

    FMenuVS::FParameters vertex_parameters;
    vertex_parameters.MenuTransform = transform;
    SetShaderParameters(command_list, vs, vs.GetVertexShader(), vertex_parameters);

    FMenuPS::FParameters pixel_parameters;
    pixel_parameters.MenuAtlas = atlas.TextureRHI;
    pixel_parameters.MenuSampler = atlas.SamplerStateRHI;
    pixel_parameters.MenuGamma = gamma;
    SetShaderParameters(command_list, ps, ps.GetPixelShader(), pixel_parameters);
}

void draw_list(FRHICommandList& command_list,
               TConstArrayView<ImDrawVert> vertices,
               TConstArrayView<ImDrawIdx> indices,
               TConstArrayView<ImDrawCmd> commands,
               FIntPoint size,
               float dpi_scale) {
    auto const vertex_buffer{UE::RHIResourceUtils::CreateVertexBufferFromArray(
        command_list, TEXT("Menu.Vertices"), BUF_Volatile, vertices)};
    auto const index_buffer{UE::RHIResourceUtils::CreateIndexBufferFromArray(
        command_list, TEXT("Menu.Indices"), BUF_Volatile, indices)};
    command_list.SetStreamSource(0, vertex_buffer, 0);

    for (auto const& command : commands) {
        auto const rect{command.ClipRect};
        FIntRect clip{FMath::FloorToInt(rect.x * dpi_scale),
                      FMath::FloorToInt(rect.y * dpi_scale),
                      FMath::CeilToInt(rect.z * dpi_scale),
                      FMath::CeilToInt(rect.w * dpi_scale)};
        clip.Clip(FIntRect{FIntPoint::ZeroValue, size});
        if (clip.IsEmpty() || command.ElemCount == 0) {
            continue;
        }

        command_list.SetScissorRect(true, clip.Min.X, clip.Min.Y, clip.Max.X, clip.Max.Y);
        command_list.DrawIndexedPrimitive(index_buffer,
                                          command.VtxOffset,
                                          0,
                                          vertices.Num() - command.VtxOffset,
                                          command.IdxOffset,
                                          command.ElemCount / 3,
                                          1);
    }
    command_list.SetScissorRect(false, 0, 0, 0, 0);
}
}

auto create_menu_atlas(ImDrawData const& data) -> UTexture2D* {
    if (!data.TotalIdxCount) {
        return nullptr;
    }

    check(data.Textures && data.Textures->Size == 1);
    auto const& atlas{*data.Textures->front()};
    check(atlas.GetTexID() == 1 && atlas.Format == ImTextureFormat_RGBA32);
    TConstArrayView64<uint8> const pixels{atlas.Pixels, atlas.GetSizeInBytes()};
    auto* const texture{
        UTexture2D::CreateTransient(atlas.Width, atlas.Height, PF_R8G8B8A8, NAME_None, pixels)};
    texture->SRGB = false;
    texture->Filter = TF_Bilinear;
    texture->UpdateResource();
    return texture;
}

void draw_menu(FCanvas& canvas, ImDrawData const& data, UTexture2D& atlas) {
    check(IsInGameThread());
    auto* const resource{atlas.GetResource()};
    if (!resource || !data.TotalIdxCount || GUsingNullRHI) {
        return;
    }

    // The native menu uses a single viewport in window pixels.
    check(data.DisplayPos.x == 0 && data.DisplayPos.y == 0);
    check(data.FramebufferScale.x == 1 && data.FramebufferScale.y == 1);
    FMatrix44f const transform{canvas.GetTransformStack().Top().GetMatrix()};
    auto const* target{canvas.GetRenderTarget()};
    auto const size{target->GetSizeXY()};
    auto const gamma{1.f / target->GetDisplayGamma()};
    auto const dpi_scale{canvas.GetDPIScale()};

    canvas.Flush_GameThread();
    FCanvasRenderThreadScope scope{canvas};
    for (auto const* list : data.CmdLists) {
        if (list->IdxBuffer.empty()) {
            continue;
        }

        // Render work can outlive the next native NewFrame(). Keep only owned data.
        TArray<ImDrawCmd> commands{list->CmdBuffer.Data, list->CmdBuffer.Size};
        for (auto& command : commands) {
            check(!command.UserCallback && command.GetTexID() == 1);
            command.TexRef = {};
            command.UserCallback = nullptr;
            command.UserCallbackData = nullptr;
        }

        scope.AddPass(TEXT("Menu"),
                      [resource,
                       transform,
                       gamma,
                       size,
                       dpi_scale,
                       vertices = TArray<ImDrawVert>{list->VtxBuffer.Data, list->VtxBuffer.Size},
                       indices = TArray<ImDrawIdx>{list->IdxBuffer.Data, list->IdxBuffer.Size},
                       commands = MoveTemp(commands)](FRHICommandList& command_list) {
                          menu_rendering::bind_pipeline(command_list, *resource, transform, gamma);
                          menu_rendering::draw_list(
                              command_list, vertices, indices, commands, size, dpi_scale);
                      });
    }
}
}
