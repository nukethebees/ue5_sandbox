#include "SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h"

#include <SandboxCore/TraceScope.h>

#include "CommonRenderResources.h"
#include "Engine/World.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MeshDrawShaderBindings.h"
#include "MeshMaterialShader.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveViewRelevance.h"
#include "RenderingThread.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "UObject/ConstructorHelpers.h"
#include "VertexFactory.h"

namespace SandboxShaders::EnergyBomb {

// Flash, crystals and spherical shockwave in EnergyBomb.ush.
inline constexpr uint32 vertices_per_bomb{6 + 12 * 4 * 6 + 20 * 12 * 6};
struct FDrawRange {
    uint32 first;
    uint32 count;
    FVector4f radii_duration_intensity{};
    FVector4f colour_speed{};
};

struct FUpload {
    TArray<FVector4f> instances;
    TArray<FDrawRange> draws;
    TAtomic<bool> in_flight{false};
};

struct FBatchData final : public FOneFrameResource {
    FShaderResourceViewRHIRef instances;
    FDrawRange range{};
    float time{};
};

class FEnergyBombShaderParameters final : public FVertexFactoryShaderParameters {
    DECLARE_TYPE_LAYOUT(FEnergyBombShaderParameters, NonVirtual);
  public:
    void Bind(FShaderParameterMap const& parameter_map) {
        instances_.Bind(parameter_map, TEXT("EnergyBombData"));
        first_.Bind(parameter_map, TEXT("EnergyBombFirst"));
        style_.Bind(parameter_map, TEXT("EnergyBombStyle"));
        colour_.Bind(parameter_map, TEXT("EnergyBombColourSpeed"));
        time_.Bind(parameter_map, TEXT("EnergyBombTime"));
    }

    void GetElementShaderBindings(FSceneInterface const* scene,
                                  FSceneView const* view,
                                  FMeshMaterialShader const* shader,
                                  EVertexInputStreamType input_stream_type,
                                  ERHIFeatureLevel::Type feature_level,
                                  FVertexFactory const* vertex_factory,
                                  FMeshBatchElement const& batch_element,
                                  FMeshDrawSingleShaderBindings& shader_bindings,
                                  FVertexInputStreamArray& vertex_streams) const {
        auto const& data{*static_cast<FBatchData const*>(batch_element.UserData)};
        shader_bindings.Add(instances_, data.instances);
        shader_bindings.Add(first_, data.range.first);
        shader_bindings.Add(style_, data.range.radii_duration_intensity);
        shader_bindings.Add(colour_, data.range.colour_speed);
        shader_bindings.Add(time_, data.time);
    }
  private:
    LAYOUT_FIELD(FShaderResourceParameter, instances_);
    LAYOUT_FIELD(FShaderParameter, first_);
    LAYOUT_FIELD(FShaderParameter, style_);
    LAYOUT_FIELD(FShaderParameter, colour_);
    LAYOUT_FIELD(FShaderParameter, time_);
};

IMPLEMENT_TYPE_LAYOUT(FEnergyBombShaderParameters);

class FEnergyBombVertexFactory final : public FVertexFactory {
    DECLARE_VERTEX_FACTORY_TYPE(FEnergyBombVertexFactory);
  public:
    explicit FEnergyBombVertexFactory(ERHIFeatureLevel::Type feature_level)
        : FVertexFactory{feature_level} {}

    void InitRHI(FRHICommandListBase& command_list) override {
        SetDeclaration(GEmptyVertexDeclaration.VertexDeclarationRHI);
    }

    static auto
        ShouldCompilePermutation(FVertexFactoryShaderPermutationParameters const& parameters)
            -> bool {
        auto const& material{parameters.MaterialParameters};
        auto const matches{material.MaterialDomain == MD_Surface &&
                           material.BlendMode == BLEND_Additive &&
                           material.ShadingModels.HasShadingModel(MSM_Unlit) &&
                           material.bIsUsedWithParticleSprites};
        return IsFeatureLevelSupported(parameters.Platform, ERHIFeatureLevel::SM5) &&
               (matches || material.bIsSpecialEngineMaterial);
    }
};

IMPLEMENT_VERTEX_FACTORY_PARAMETER_TYPE(FEnergyBombVertexFactory,
                                        SF_Vertex,
                                        FEnergyBombShaderParameters);
IMPLEMENT_VERTEX_FACTORY_TYPE(
    FEnergyBombVertexFactory,
    "/Plugin/SandboxShaders/Private/EnergyBomb/EnergyBombVertexFactory.ush",
    EVertexFactoryFlags::UsedWithMaterials);

class FSceneProxy final : public FPrimitiveSceneProxy {
  public:
    FSceneProxy(UEnergyBombRendererComponent const* component,
                UMaterialInterface const* material,
                TSharedRef<FUpload> initial)
        : FPrimitiveSceneProxy{component}
        , factory_{GetScene().GetFeatureLevel()}
        , material_proxy_{material->GetRenderProxy()}
        , material_relevance_{material->GetRelevance_Concurrent(GetScene().GetShaderPlatform())}
        , initial_{MoveTemp(initial)} {
        bWillEverBeLit = false;
    }

    void CreateRenderThreadResources(FRHICommandListBase& command_list) override {
        factory_.InitResource(command_list);
        upload(command_list, *initial_);
        initial_.Reset();
    }

    void upload(FRHICommandListBase& command_list, FUpload& data) {
        SANDBOX_TRACE_SCOPE("UE explosion upload");
        draws_.Reset();
        draws_.Append(data.draws);
        auto const count{static_cast<uint32>(data.instances.Num())};
        if (count > capacity_) {
            SANDBOX_TRACE_SCOPE("UE explosion buffer growth");
            capacity_ = FMath::RoundUpToPowerOfTwo(count);
            buffer_ = command_list.CreateBuffer(
                FRHIBufferCreateDesc::CreateVertex<FVector4f>(TEXT("EnergyBomb.Instances"),
                                                              capacity_)
                    .AddUsage(EBufferUsageFlags::Dynamic | EBufferUsageFlags::ShaderResource)
                    .DetermineInitialState());
            instances_ =
                command_list.CreateShaderResourceView(buffer_,
                                                      FRHIViewDesc::CreateBufferSRV()
                                                          .SetType(FRHIViewDesc::EBufferType::Typed)
                                                          .SetFormat(PF_A32B32G32R32F));
        }
        if (count > 0) {
            auto const bytes{count * uint32(sizeof(FVector4f))};
            void* destination{command_list.LockBuffer(buffer_, 0, bytes, RLM_WriteOnly)};
            FMemory::Memcpy(destination, data.instances.GetData(), bytes);
            command_list.UnlockBuffer(buffer_);
        }
        data.in_flight.Store(false);
    }

    void DestroyRenderThreadResources() override {
        instances_.SafeRelease();
        buffer_.SafeRelease();
        factory_.ReleaseResource();
    }

    void GetDynamicMeshElements(TArray<FSceneView const*> const& views,
                                FSceneViewFamily const& view_family,
                                uint32 visibility_map,
                                FMeshElementCollector& collector) const override {
        if (draws_.IsEmpty()) {
            return;
        }
        SANDBOX_TRACE_SCOPE("UE explosion draws");
        auto const view_count{views.Num()};
        for (int32 index{}; index < view_count; ++index) {
            if ((visibility_map & (1u << index)) == 0) {
                continue;
            }

            for (auto const& range : draws_) {
                auto& data{collector.AllocateOneFrameResource<FBatchData>()};
                data.instances = instances_;
                data.range = range;
                data.time = static_cast<float>(view_family.Time.GetWorldTimeSeconds());

                auto& mesh{collector.AllocateMesh()};
                mesh.VertexFactory = &factory_;
                mesh.MaterialRenderProxy = material_proxy_;
                mesh.Type = PT_TriangleList;
                mesh.DepthPriorityGroup = SDPG_World;
                mesh.CastShadow = false;
                mesh.bUseAsOccluder = false;
                mesh.bCanApplyViewModeOverrides = false;
                mesh.bDisableBackfaceCulling = true;

                auto& element{mesh.Elements[0]};
                element.NumPrimitives = vertices_per_bomb / 3;
                element.NumInstances = range.count;
                element.MinVertexIndex = 0;
                element.MaxVertexIndex = vertices_per_bomb - 1;
                element.PrimitiveUniformBuffer = GetUniformBuffer();
                element.UserData = &data;
                collector.AddMesh(index, mesh);
            }
        }
    }

    auto GetViewRelevance(FSceneView const* view) const -> FPrimitiveViewRelevance override {
        FPrimitiveViewRelevance relevance;
        relevance.bDrawRelevance = IsShown(view);
        relevance.bDynamicRelevance = true;
        relevance.bRenderInMainPass = ShouldRenderInMainPass();
        material_relevance_.SetPrimitiveViewRelevance(relevance);
        return relevance;
    }

    auto GetMemoryFootprint() const -> uint32 override {
        return sizeof(*this) + draws_.GetAllocatedSize() + FPrimitiveSceneProxy::GetAllocatedSize();
    }

    auto GetTypeHash() const -> SIZE_T override {
        static size_t unique_pointer;
        return reinterpret_cast<size_t>(&unique_pointer);
    }
  private:
    FEnergyBombVertexFactory factory_;
    FMaterialRenderProxy const* material_proxy_;
    FMaterialRelevance material_relevance_;
    TSharedPtr<FUpload> initial_;
    TArray<FDrawRange> draws_;
    uint32 capacity_{};
    FBufferRHIRef buffer_;
    FShaderResourceViewRHIRef instances_;
};

} // namespace SandboxShaders::EnergyBomb

UEnergyBombRendererComponent::UEnergyBombRendererComponent() {
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCastShadow(false);
    CanCharacterStepUpOn = ECB_No;

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> const material{
        TEXT("/SandboxShaders/GpuStarfield/M_GpuStarfield.M_GpuStarfield")};
    material_ = material.Object;
}

void UEnergyBombRendererComponent::spawn_bomb(FVector const& world_location,
                                              FEnergyBombSettings const& settings) {
    FVector3f const centre{world_location};
    spawn_bombs(MakeArrayView(&centre, 1), settings);
}

void UEnergyBombRendererComponent::spawn_bombs(TConstArrayView<FVector3f> centres,
                                               FEnergyBombSettings const& settings) {
    if (centres.IsEmpty() || settings.radius <= 0.f || settings.duration <= 0.f ||
        settings.intensity <= 0.f) {
        return;
    }
    auto* batch{batches_.FindByPredicate([&](FBatch const& b) { return b.settings == settings; })};
    if (!batch) {
        batch = batches_.FindByPredicate([](FBatch const& b) { return b.instances.IsEmpty(); });
        if (!batch) {
            batch = &batches_.AddDefaulted_GetRef();
        }
        batch->settings = settings;
    }
    auto const now{static_cast<float>(GetWorld()->GetTimeSeconds())};
    auto const count{centres.Num()};
    auto const first{batch->instances.AddUninitialized(count)};
    for (int32 i{}; i < count; ++i) {
        batch->instances[first + i] = FVector4f{centres[i], now};
    }
    if (!added_) {
        added_ = true;
        SetComponentTickEnabled(true);
    }
}

void UEnergyBombRendererComponent::clear_bombs() {
    for (auto& batch : batches_) {
        batch.instances.Reset();
    }
    added_ = false;
    world_bounds_.Init();
    SetComponentTickEnabled(false);
    MarkRenderTransformDirty();
    MarkRenderDynamicDataDirty();
}

void UEnergyBombRendererComponent::TickComponent(float delta_time,
                                                 ELevelTick tick_type,
                                                 FActorComponentTickFunction* tick_function) {
    Super::TickComponent(delta_time, tick_type, tick_function);
    SANDBOX_TRACE_SCOPE("UE explosion maintenance");
    auto const now{static_cast<float>(GetWorld()->GetTimeSeconds())};
    bool changed{added_};
    added_ = false;
    for (auto& batch : batches_) {
        // Within a style, insertion order is also expiry order.
        int32 expired{};
        auto const count{batch.instances.Num()};
        while (expired < count && now >= batch.instances[expired].W + batch.settings.duration) {
            ++expired;
        }
        if (expired > 0) {
            batch.instances.RemoveAt(0, expired, EAllowShrinking::No);
            changed = true;
        }
    }
    if (!changed) {
        return;
    }

    FBox bounds{ForceInit};
    for (auto const& batch : batches_) {
        if (batch.instances.IsEmpty()) {
            continue;
        }
        FBox3f centres{ForceInit};
        for (auto const& instance : batch.instances) {
            centres += FVector3f{instance};
        }
        auto const& style{batch.settings};
        bounds += FBox{centres.ExpandBy(
            style.radius * FMath::Max(style.inner_size_multiplier, style.outer_wave_multiplier))};
    }
    world_bounds_ = bounds;
    MarkRenderTransformDirty();
    MarkRenderDynamicDataDirty();
    if (!bounds.IsValid) {
        SetComponentTickEnabled(false);
    }
}

TSharedRef<SandboxShaders::EnergyBomb::FUpload> UEnergyBombRendererComponent::snapshot() {
    using namespace SandboxShaders::EnergyBomb;
    SANDBOX_TRACE_SCOPE("UE explosion staging");
    auto* slot{staging_.FindByPredicate([](auto const& item) { return !item->in_flight.Load(); })};
    if (!slot) {
        slot = &staging_.Add_GetRef(MakeShared<FUpload>());
    }
    auto& data{**slot};
    data.in_flight.Store(true);
    data.instances.Reset();
    data.draws.Reset();
    for (auto const& batch : batches_) {
        if (batch.instances.IsEmpty()) {
            continue;
        }
        auto const& s{batch.settings};
        data.draws.Add({static_cast<uint32>(data.instances.Num()),
                        static_cast<uint32>(batch.instances.Num()),
                        FVector4f{s.radius * s.inner_size_multiplier,
                                  s.radius * s.outer_wave_multiplier,
                                  s.duration,
                                  s.intensity},
                        FVector4f{s.colour.R, s.colour.G, s.colour.B, s.inner_expansion_speed}});
        data.instances.Append(batch.instances);
    }
    return *slot;
}

FPrimitiveSceneProxy* UEnergyBombRendererComponent::CreateSceneProxy() {
    SANDBOX_TRACE_SCOPE("UE explosion proxy");
    if (!IsValid(material_)) {
        return nullptr;
    }
    return new SandboxShaders::EnergyBomb::FSceneProxy{this, material_, snapshot()};
}

void UEnergyBombRendererComponent::SendRenderDynamicData_Concurrent() {
    Super::SendRenderDynamicData_Concurrent();
    if (SceneProxy) {
        auto* proxy{static_cast<SandboxShaders::EnergyBomb::FSceneProxy*>(SceneProxy)};
        ENQUEUE_RENDER_COMMAND(UpdateEnergyBombs)(
            [proxy, data = snapshot()](FRHICommandListImmediate& commands) {
                proxy->upload(commands, *data);
            });
    }
}

FBoxSphereBounds UEnergyBombRendererComponent::CalcBounds(FTransform const& local_to_world) const {
    return world_bounds_.IsValid
             ? FBoxSphereBounds{world_bounds_}
             : FBoxSphereBounds{local_to_world.GetLocation(), FVector::ZeroVector, 0.};
}

void UEnergyBombRendererComponent::GetUsedMaterials(TArray<UMaterialInterface*>& out_materials,
                                                    bool get_debug_materials) const {
    if (IsValid(material_)) {
        out_materials.AddUnique(material_);
    }
}
