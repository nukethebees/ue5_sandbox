#include "SandboxShaders/ExplosionEffect/ExplosionEffectRendererComponent.h"

#include "PostProcess/PostProcessMaterialInputs.h"
#include "SceneViewExtension.h"

#include "CommonRenderResources.h"
#include "Engine/World.h"
#include "GlobalShader.h"
#include "Misc/App.h"
#include "PipelineStateCache.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "SceneView.h"
#include "ShaderParameterStruct.h"

namespace SandboxShaders::ExplosionEffect {
CSV_DEFINE_CATEGORY(ExplosionEffect, true);
inline constexpr uint32 capacity{32768};
inline constexpr uint32 group_size{128};
inline constexpr uint32 priority_buckets{128};
inline constexpr uint32 draw_limit{1024};
inline constexpr uint32 detail_count{3};

struct FExplosionPacket {
    ioj::ExplosionSpawn spawn;
    float start_time;
};
static_assert(sizeof(FExplosionPacket) == 20);

using FExplosionConfiguration = ioj::ExplosionConfiguration;

struct FSpawnBatch {
    TArray<ioj::ExplosionSpawn> spawns;
    float start_time{};
};

BEGIN_SHADER_PARAMETER_STRUCT(FComputeParameters, )
SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
SHADER_PARAMETER(uint32, Capacity)
SHADER_PARAMETER(uint32, SpawnCount)
SHADER_PARAMETER(float, Now)
SHADER_PARAMETER(FVector2f, ViewportSize)
SHADER_PARAMETER_ARRAY(FVector4f, Frustum, [6])
SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FExplosionPacket>, ActivePackets)
SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, ActiveCount)
SHADER_PARAMETER(float, SpawnTime)
SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FExplosionEffectSpawn>, SpawnData)
SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FExplosionConfiguration>, Configurations)
SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<FExplosionPacket>, NextPackets)
SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, NextCount)
SHADER_PARAMETER_RDG_BUFFER_UAV(RWBuffer<uint>, WorkArgs)
SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, Heads)
SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint2>, Candidates)
SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, MinimumArea)
SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, GlareSum)
SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, SelectedOut)
SHADER_PARAMETER_RDG_BUFFER_UAV(RWBuffer<uint>, DrawArgsOut)
RDG_BUFFER_ACCESS(DispatchArgs, ERHIAccess::IndirectArgs)
END_SHADER_PARAMETER_STRUCT()

BEGIN_SHADER_PARAMETER_STRUCT(FDrawParameters, )
SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneDepth)
SHADER_PARAMETER(float, Now)
SHADER_PARAMETER(uint32, Detail)
SHADER_PARAMETER(FVector4f, DrawRect)
SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FExplosionPacket>, ActivePackets)
SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FExplosionConfiguration>, Configurations)
SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, Selected)
SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, GlareValue)
RDG_BUFFER_ACCESS(DrawArgs, ERHIAccess::IndirectArgs)
RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

#define EXPLOSION_SHADER(Class, Parameters, Entry, Frequency)                                     \
    class Class final : public FGlobalShader {                                                    \
      public:                                                                                     \
        DECLARE_GLOBAL_SHADER(Class);                                                             \
        using FParameters = Parameters;                                                           \
        SHADER_USE_PARAMETER_STRUCT(Class, FGlobalShader);                                        \
        static bool ShouldCompilePermutation(FGlobalShaderPermutationParameters const& params) {  \
            return IsFeatureLevelSupported(params.Platform, ERHIFeatureLevel::SM5);               \
        }                                                                                         \
    };                                                                                            \
    IMPLEMENT_GLOBAL_SHADER(Class,                                                                \
                            "/Plugin/SandboxShaders/Private/ExplosionEffect/ExplosionEffect.usf", \
                            Entry,                                                                \
                            Frequency)

EXPLOSION_SHADER(FDispatch, FComputeParameters, "dispatch_cs", SF_Compute);
EXPLOSION_SHADER(FExpire, FComputeParameters, "expire_cs", SF_Compute);
EXPLOSION_SHADER(FAppend, FComputeParameters, "append_cs", SF_Compute);
EXPLOSION_SHADER(FFinish, FComputeParameters, "finish_cs", SF_Compute);
EXPLOSION_SHADER(FClassify, FComputeParameters, "classify_cs", SF_Compute);
EXPLOSION_SHADER(FSelect, FComputeParameters, "select_cs", SF_Compute);
EXPLOSION_SHADER(FExplosionVS, FDrawParameters, "draw_vs", SF_Vertex);
EXPLOSION_SHADER(FExplosionPS, FDrawParameters, "draw_ps", SF_Pixel);
EXPLOSION_SHADER(FGlareVS, FDrawParameters, "glare_vs", SF_Vertex);
EXPLOSION_SHADER(FGlarePS, FDrawParameters, "glare_ps", SF_Pixel);

#undef EXPLOSION_SHADER

static FRDGBufferRef create_uint_buffer(FRDGBuilder& graph, uint32 count, TCHAR const* name) {
    return graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), count), name);
}

static FRDGBufferRef
    build_dispatch_args(FRDGBuilder& graph, FGlobalShaderMap* shaders, FRDGBufferRef count) {
    auto const dispatch{
        graph.CreateBuffer(FRDGBufferDesc::CreateIndirectDesc<FRHIDispatchIndirectParameters>(),
                           TEXT("ExplosionEffect.DispatchArgs"))};
    auto* const params{graph.AllocParameters<FComputeParameters>()};
    params->ActiveCount = graph.CreateSRV(count);
    params->WorkArgs = graph.CreateUAV(dispatch, PF_R32_UINT);
    FComputeShaderUtils::AddPass(graph,
                                 RDG_EVENT_NAME("Explosions.PrepareDispatch"),
                                 TShaderMapRef<FDispatch>{shaders},
                                 params,
                                 FIntVector{1, 1, 1});
    return dispatch;
}

template <class TVertexShader, class TPixelShader>
static void draw(FRDGBuilder& graph,
                 FGlobalShaderMap* shaders,
                 FDrawParameters* params,
                 FIntRect rect,
                 uint32 arg_index,
                 FRHIBlendState* blend) {
    TShaderMapRef<TVertexShader> const vs{shaders};
    TShaderMapRef<TPixelShader> const ps{shaders};
    ClearUnusedGraphResources(vs, ps, params);
    graph.AddPass(
        RDG_EVENT_NAME("Explosions.Draw %u", arg_index),
        params,
        ERDGPassFlags::Raster,
        [params, rect, arg_index, blend, vs, ps](FRHICommandList& commands) {
            commands.SetViewport(rect.Min.X, rect.Min.Y, 0.f, rect.Max.X, rect.Max.Y, 1.f);
            FGraphicsPipelineStateInitializer pipeline;
            commands.ApplyCachedRenderTargets(pipeline);
            pipeline.BlendState = blend;
            pipeline.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
            pipeline.DepthStencilState = TStaticDepthStencilState<false, CF_Always>::GetRHI();
            pipeline.BoundShaderState.VertexDeclarationRHI =
                GEmptyVertexDeclaration.VertexDeclarationRHI;
            pipeline.BoundShaderState.VertexShaderRHI = vs.GetVertexShader();
            pipeline.BoundShaderState.PixelShaderRHI = ps.GetPixelShader();
            pipeline.PrimitiveType = PT_TriangleList;
            SetGraphicsPipelineState(commands, pipeline, 0);
            SetShaderParameters(commands, vs, vs.GetVertexShader(), *params);
            SetShaderParameters(commands, ps, ps.GetPixelShader(), *params);
            commands.DrawPrimitiveIndirect(params->DrawArgs->GetIndirectRHICallBuffer(),
                                           arg_index * sizeof(FRHIDrawIndirectParameters));
        });
}

class FRenderer final : public FWorldSceneViewExtension {
  public:
    FRenderer(FAutoRegister const& registration, UWorld* world)
        : FWorldSceneViewExtension{registration, world} {}

    void enqueue(TArray<FExplosionConfiguration>&& configurations,
                 TArray<FSpawnBatch>&& batches,
                 float simulation_time) {
        check(IsInRenderingThread());
        if (!configurations.IsEmpty()) {
            pending_configurations_ = MoveTemp(configurations);
        }
        incoming_.Append(MoveTemp(batches));
        now_ = simulation_time;
    }

    void clear() {
        check(IsInRenderingThread());
        incoming_.Reset();
        now_ = 0.f;
        pending_configurations_.Reset();
        configuration_buffer_.SafeRelease();
        for (auto& buffer : packets_) {
            buffer.SafeRelease();
        }
        for (auto& count : counts_) {
            count.SafeRelease();
        }
    }

    void PreRenderViewFamily_RenderThread(FRDGBuilder& graph, FSceneViewFamily& family) override {
        auto const configuration_buffer{upload_configurations(graph)};
        if (!counts_[0] && incoming_.IsEmpty()) {
            CSV_CUSTOM_STAT(ExplosionEffect, UploadBytes, 0, ECsvCustomStatOp::Set);
            return;
        }

        if (!counts_[0]) {
            auto const packet_desc{
                FRDGBufferDesc::CreateStructuredDesc(sizeof(FExplosionPacket), capacity)};
            auto const count_desc{FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), 1)};
            for (uint32 i{}; i < UE_ARRAY_COUNT(packets_); ++i) {
                packets_[i] = AllocatePooledBuffer(packet_desc, TEXT("ExplosionEffect.Packets"));
                counts_[i] = AllocatePooledBuffer(count_desc, TEXT("ExplosionEffect.Count"));
            }
            AddClearUAVPass(
                graph, graph.CreateUAV(graph.RegisterExternalBuffer(counts_[current_])), 0u);
        }

        auto* const shaders{GetGlobalShaderMap(family.GetFeatureLevel())};
        auto const next{1u - current_};
        auto const old_count{graph.RegisterExternalBuffer(counts_[current_])};
        auto const new_count{graph.RegisterExternalBuffer(counts_[next])};
        auto const new_packets{graph.RegisterExternalBuffer(packets_[next])};
        auto const dispatch{build_dispatch_args(graph, shaders, old_count)};
        AddClearUAVPass(graph, graph.CreateUAV(new_count), 0u);

        auto* const expire{graph.AllocParameters<FComputeParameters>()};
        expire->Now = now_;
        expire->Configurations = graph.CreateSRV(configuration_buffer);
        expire->ActivePackets = graph.CreateSRV(graph.RegisterExternalBuffer(packets_[current_]));
        expire->ActiveCount = graph.CreateSRV(old_count);
        expire->NextPackets = graph.CreateUAV(new_packets);
        expire->NextCount = graph.CreateUAV(new_count);
        expire->DispatchArgs = dispatch;
        FComputeShaderUtils::AddPass(graph,
                                     RDG_EVENT_NAME("Explosions.Expire"),
                                     TShaderMapRef<FExpire>{shaders},
                                     expire,
                                     dispatch,
                                     0);

        uint32 remaining{capacity};
        uint32 upload_bytes{};
        for (auto const& batch : incoming_) {
            if (remaining == 0) {
                break;
            }
            auto const spawn_count{FMath::Min(static_cast<uint32>(batch.spawns.Num()), remaining)};
            remaining -= spawn_count;
            auto const bytes{static_cast<uint32>(spawn_count * sizeof(ioj::ExplosionSpawn))};
            upload_bytes += bytes;
            auto const upload{CreateStructuredBuffer(graph,
                                                     TEXT("ExplosionEffect.Spawns"),
                                                     sizeof(ioj::ExplosionSpawn),
                                                     spawn_count,
                                                     batch.spawns.GetData(),
                                                     bytes)};

            auto* const append{graph.AllocParameters<FComputeParameters>()};
            append->Capacity = capacity;
            append->SpawnCount = spawn_count;
            append->SpawnTime = batch.start_time;
            append->ActiveCount = graph.CreateSRV(new_count);
            append->SpawnData = graph.CreateSRV(upload);
            append->NextPackets = graph.CreateUAV(new_packets);
            FComputeShaderUtils::AddPass(
                graph,
                RDG_EVENT_NAME("Explosions.Append"),
                TShaderMapRef<FAppend>{shaders},
                append,
                FIntVector{
                    static_cast<int32>(FMath::DivideAndRoundUp(spawn_count, group_size)), 1, 1});

            auto* const finish{graph.AllocParameters<FComputeParameters>()};
            finish->SpawnCount = spawn_count;
            finish->Capacity = capacity;
            finish->NextCount = graph.CreateUAV(new_count);
            FComputeShaderUtils::AddPass(graph,
                                         RDG_EVENT_NAME("Explosions.PublishCount"),
                                         TShaderMapRef<FFinish>{shaders},
                                         finish,
                                         FIntVector{1, 1, 1});
        }

        incoming_.Reset();
        CSV_CUSTOM_STAT(
            ExplosionEffect, UploadBytes, static_cast<int32>(upload_bytes), ECsvCustomStatOp::Set);
        current_ = next;
    }

    void SubscribeToPostProcessingPass(EPostProcessingPass pass,
                                       FSceneView const& view,
                                       FPostProcessingPassDelegateArray& callbacks,
                                       bool enabled) override {
        if (pass == EPostProcessingPass::BeforeDOF && view.bIsGameView && counts_[current_]) {
            callbacks.Add(FAfterPassCallbackDelegate::CreateRaw(this, &FRenderer::render_view));
        }
    }

  private:
    FRDGBufferRef upload_configurations(FRDGBuilder& graph) {
        if (!pending_configurations_.IsEmpty()) {
            auto const count{static_cast<uint32>(pending_configurations_.Num())};
            auto const descriptor{
                FRDGBufferDesc::CreateStructuredDesc(sizeof(FExplosionConfiguration), count)};
            configuration_buffer_ =
                AllocatePooledBuffer(descriptor, TEXT("ExplosionEffect.Configurations"));
            auto const buffer{graph.RegisterExternalBuffer(configuration_buffer_)};
            graph.QueueBufferUpload(buffer, MakeArrayView(pending_configurations_));
            pending_configurations_.Reset();
            CSV_CUSTOM_STAT(ExplosionEffect,
                            ConfigurationBytes,
                            static_cast<int32>(count * sizeof(FExplosionConfiguration)),
                            ECsvCustomStatOp::Accumulate);
            return buffer;
        }

        return configuration_buffer_ ? graph.RegisterExternalBuffer(configuration_buffer_)
                                     : nullptr;
    }

    FScreenPassTexture render_view(FRDGBuilder& graph,
                                   FSceneView const& view,
                                   FPostProcessMaterialInputs const& inputs) {
        if (!inputs.SceneTextures.SceneTextures) {
            return inputs.ReturnUntouchedSceneColorForPostProcessing(graph);
        }
        auto const scene_colour{inputs.ReturnUntouchedSceneColorForPostProcessing(graph)};
        auto const rect{scene_colour.ViewRect};
        FVector2f const viewport{static_cast<float>(rect.Width()),
                                 static_cast<float>(rect.Height())};
        auto* const shaders{GetGlobalShaderMap(view.GetFeatureLevel())};
        auto const active_count{graph.RegisterExternalBuffer(counts_[current_])};
        auto const active_packets{graph.RegisterExternalBuffer(packets_[current_])};
        auto const dispatch{build_dispatch_args(graph, shaders, active_count)};
        auto const heads{
            create_uint_buffer(graph, 2 * priority_buckets, TEXT("ExplosionEffect.Buckets"))};
        auto const candidates{graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(8, capacity),
                                                 TEXT("ExplosionEffect.Candidates"))};
        auto const minimum_area{create_uint_buffer(graph, 1, TEXT("ExplosionEffect.MinimumArea"))};
        auto const glare{create_uint_buffer(graph, 1, TEXT("ExplosionEffect.Glare"))};
        auto const selected{
            create_uint_buffer(graph, detail_count * draw_limit, TEXT("ExplosionEffect.Selected"))};
        auto const draw_args{graph.CreateBuffer(
            FRDGBufferDesc::CreateIndirectDesc<FRHIDrawIndirectParameters>(detail_count + 1),
            TEXT("ExplosionEffect.DrawArgs"))};
        AddClearUAVPass(graph, graph.CreateUAV(heads), MAX_uint32);
        AddClearUAVPass(graph, graph.CreateUAV(minimum_area), MAX_uint32);
        AddClearUAVPass(graph, graph.CreateUAV(glare), 0u);

        auto* const classify{graph.AllocParameters<FComputeParameters>()};
        classify->View = view.ViewUniformBuffer;
        classify->Now = now_;
        classify->ViewportSize = viewport;
        auto const translation{view.ViewMatrices.GetPreViewTranslation()};
        auto const& planes{view.ViewFrustum.Planes};
        auto const plane_capacity{classify->Frustum.Num()};
        auto const plane_count{FMath::Min(planes.Num(), plane_capacity)};
        for (int32 index{}; index < plane_count; ++index) {
            auto const& plane{planes[index]};
            auto const offset{-plane.W - FVector{plane}.Dot(translation)};
            classify->Frustum[index] = FVector4f{static_cast<float>(plane.X),
                                                 static_cast<float>(plane.Y),
                                                 static_cast<float>(plane.Z),
                                                 static_cast<float>(offset)};
        }
        for (int32 index{plane_count}; index < plane_capacity; ++index) {
            classify->Frustum[index] = FVector4f{0.f, 0.f, 0.f, 0.f};
        }
        auto const configurations{
            graph.CreateSRV(graph.RegisterExternalBuffer(configuration_buffer_))};
        classify->Configurations = configurations;
        classify->ActivePackets = graph.CreateSRV(active_packets);
        classify->ActiveCount = graph.CreateSRV(active_count);
        classify->Heads = graph.CreateUAV(heads);
        classify->Candidates = graph.CreateUAV(candidates);
        classify->GlareSum = graph.CreateUAV(glare);
        classify->MinimumArea = graph.CreateUAV(minimum_area);
        classify->DispatchArgs = dispatch;
        FComputeShaderUtils::AddPass(graph,
                                     RDG_EVENT_NAME("Explosions.Classify"),
                                     TShaderMapRef<FClassify>{shaders},
                                     classify,
                                     dispatch,
                                     0);

        auto* const select{graph.AllocParameters<FComputeParameters>()};
        select->ViewportSize = viewport;
        select->Heads = graph.CreateUAV(heads);
        select->Candidates = graph.CreateUAV(candidates);
        select->GlareSum = graph.CreateUAV(glare);
        select->MinimumArea = graph.CreateUAV(minimum_area);
        select->SelectedOut = graph.CreateUAV(selected);
        select->DrawArgsOut = graph.CreateUAV(draw_args, PF_R32_UINT);
        FComputeShaderUtils::AddPass(graph,
                                     RDG_EVENT_NAME("Explosions.Select"),
                                     TShaderMapRef<FSelect>{shaders},
                                     select,
                                     FIntVector{1, 1, 1});

        for (uint32 detail{}; detail < detail_count; ++detail) {
            auto* const params{graph.AllocParameters<FDrawParameters>()};
            params->View = view.ViewUniformBuffer;
            params->SceneDepth =
                inputs.SceneTextures.SceneTextures->GetContents()->SceneDepthTexture;
            params->Now = now_;
            params->DrawRect = FVector4f{static_cast<float>(rect.Min.X),
                                         static_cast<float>(rect.Min.Y),
                                         1.f / viewport.X,
                                         1.f / viewport.Y};
            params->Detail = detail;
            params->Configurations = configurations;
            params->ActivePackets = graph.CreateSRV(active_packets);
            params->Selected = graph.CreateSRV(selected);
            params->DrawArgs = draw_args;
            params->RenderTargets[0] =
                FRenderTargetBinding(scene_colour.Texture, ERenderTargetLoadAction::ELoad);
            draw<FExplosionVS, FExplosionPS>(
                graph,
                shaders,
                params,
                rect,
                detail,
                TStaticBlendState<CW_RGB, BO_Add, BF_One, BF_One>::GetRHI());
        }

        auto* const params{graph.AllocParameters<FDrawParameters>()};
        params->View = view.ViewUniformBuffer;
        params->GlareValue = graph.CreateSRV(glare);
        params->DrawArgs = draw_args;
        params->RenderTargets[0] =
            FRenderTargetBinding(scene_colour.Texture, ERenderTargetLoadAction::ELoad);
        draw<FGlareVS, FGlarePS>(
            graph,
            shaders,
            params,
            rect,
            detail_count,
            TStaticBlendState<CW_RGB, BO_Add, BF_SourceAlpha, BF_InverseSourceAlpha>::GetRHI());
        CSV_CUSTOM_STAT(ExplosionEffect,
                        IndirectDraws,
                        static_cast<int32>(detail_count + 1),
                        ECsvCustomStatOp::Accumulate);
        return scene_colour;
    }

    TArray<FExplosionConfiguration> pending_configurations_;
    TArray<FSpawnBatch> incoming_;
    TRefCountPtr<FRDGPooledBuffer> configuration_buffer_;
    TRefCountPtr<FRDGPooledBuffer> packets_[2];
    TRefCountPtr<FRDGPooledBuffer> counts_[2];
    uint32 current_{};
    float now_{};
};
} // namespace SandboxShaders::ExplosionEffect

void UExplosionEffectRendererComponent::OnRegister() {
    Super::OnRegister();
    auto* const world{GetWorld()};
    if (world && world->IsGameWorld() && FApp::CanEverRender()) {
        renderer_ =
            FSceneViewExtensions::NewExtension<SandboxShaders::ExplosionEffect::FRenderer>(world);
    }
}

void UExplosionEffectRendererComponent::OnUnregister() {
    clear_explosions();
    renderer_.Reset();
    Super::OnUnregister();
}

void UExplosionEffectRendererComponent::submit(
    std::span<ioj::ExplosionConfiguration const> configurations, ioj::ExplosionFrameView view) {
    if (!renderer_) {
        return;
    }

    using namespace SandboxShaders::ExplosionEffect;
    TArray<FExplosionConfiguration> configuration_data;
    if (!configurations.empty()) {
        configuration_data.Append(configurations.data(), static_cast<int32>(configurations.size()));
    }

    TArray<FSpawnBatch> batches;
    batches.Reserve(static_cast<int32>(view.ranges.size()));
    std::size_t begin{};
    for (auto const& range : view.ranges) {
        auto const spawns{view.spawns.subspan(begin, range.end - begin)};
        auto& batch{batches.AddDefaulted_GetRef()};
        batch.spawns.Append(spawns.data(), static_cast<int32>(spawns.size()));
        batch.start_time = range.spawn_time;
        begin = range.end;
    }

    ENQUEUE_RENDER_COMMAND(UploadExplosionSpawns)(
        [renderer = renderer_,
         configurations = MoveTemp(configuration_data),
         batches = MoveTemp(batches),
         simulation_time =
             view.simulation_time](FRHICommandListImmediate&) mutable {
            renderer->enqueue(MoveTemp(configurations), MoveTemp(batches), simulation_time);
        });
}

void UExplosionEffectRendererComponent::clear_explosions() {
    if (renderer_) {
        ENQUEUE_RENDER_COMMAND(ClearExplosionEffects)(
            [renderer = renderer_](FRHICommandListImmediate&) { renderer->clear(); });
    }
}
