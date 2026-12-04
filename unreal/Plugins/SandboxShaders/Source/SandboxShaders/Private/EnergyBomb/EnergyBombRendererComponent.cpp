#include "SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h"

#include "CommonRenderResources.h"
#include "Engine/World.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MeshDrawShaderBindings.h"
#include "MeshMaterialShader.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveViewRelevance.h"
#include "RHIResourceUtils.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "UObject/ConstructorHelpers.h"
#include "VertexFactory.h"

namespace SandboxShaders::EnergyBomb {

// Flash, crystals and spherical shockwave in EnergyBomb.ush.
inline constexpr uint32 vertices_per_bomb{6 + 12 * 4 * 6 + 20 * 12 * 6};
inline constexpr int32 rows_per_bomb{3};

struct FBatchData final : public FOneFrameResource {
    FShaderResourceViewRHIRef instances;
    float time{};
};

class FEnergyBombShaderParameters final : public FVertexFactoryShaderParameters {
    DECLARE_TYPE_LAYOUT(FEnergyBombShaderParameters, NonVirtual);
  public:
    void Bind(FShaderParameterMap const& parameter_map) {
        instances_.Bind(parameter_map, TEXT("EnergyBombData"));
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
        shader_bindings.Add(time_, data.time);
    }
  private:
    LAYOUT_FIELD(FShaderResourceParameter, instances_);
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
                TArray<FVector4f>&& rows)
        : FPrimitiveSceneProxy{component}
        , factory_{GetScene().GetFeatureLevel()}
        , material_proxy_{material->GetRenderProxy()}
        , material_relevance_{material->GetRelevance_Concurrent(GetScene().GetShaderPlatform())}
        , rows_{MoveTemp(rows)} {
        bWillEverBeLit = false;
    }

    void CreateRenderThreadResources(FRHICommandListBase& command_list) override {
        factory_.InitResource(command_list);
        buffer_ = UE::RHIResourceUtils::CreateVertexBufferFromArray(command_list,
                                                                    TEXT("EnergyBomb.Instances"),
                                                                    BUF_Static | BUF_ShaderResource,
                                                                    MakeConstArrayView(rows_));
        instances_ =
            command_list.CreateShaderResourceView(buffer_,
                                                  FRHIViewDesc::CreateBufferSRV()
                                                      .SetType(FRHIViewDesc::EBufferType::Typed)
                                                      .SetFormat(PF_A32B32G32R32F));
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
        auto const view_count{views.Num()};
        for (int32 index{}; index < view_count; ++index) {
            if ((visibility_map & (1u << index)) == 0) {
                continue;
            }

            auto& data{collector.AllocateOneFrameResource<FBatchData>()};
            data.instances = instances_;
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
            element.NumInstances = rows_.Num() / rows_per_bomb;
            element.MinVertexIndex = 0;
            element.MaxVertexIndex = vertices_per_bomb - 1;
            element.PrimitiveUniformBuffer = GetUniformBuffer();
            element.UserData = &data;
            collector.AddMesh(index, mesh);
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
        return sizeof(*this) + rows_.GetAllocatedSize() + FPrimitiveSceneProxy::GetAllocatedSize();
    }

    auto GetTypeHash() const -> SIZE_T override {
        static size_t unique_pointer;
        return reinterpret_cast<size_t>(&unique_pointer);
    }
  private:
    FEnergyBombVertexFactory factory_;
    FMaterialRenderProxy const* material_proxy_;
    FMaterialRelevance material_relevance_;
    TArray<FVector4f> rows_;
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
    if (settings.radius <= 0.0f || settings.duration <= 0.0f || settings.intensity <= 0.0f) {
        return;
    }

    instances_.Add(FInstance{GetComponentTransform().InverseTransformPosition(world_location),
                             settings,
                             static_cast<float>(GetWorld()->GetTimeSeconds())});
    SetComponentTickEnabled(true);
    UpdateBounds();
    MarkRenderStateDirty();
}

void UEnergyBombRendererComponent::clear_bombs() {
    if (instances_.IsEmpty()) {
        return;
    }

    instances_.Reset();
    SetComponentTickEnabled(false);
    UpdateBounds();
    MarkRenderStateDirty();
}

void UEnergyBombRendererComponent::TickComponent(float delta_time,
                                                 ELevelTick tick_type,
                                                 FActorComponentTickFunction* tick_function) {
    Super::TickComponent(delta_time, tick_type, tick_function);

    auto const now{GetWorld()->GetTimeSeconds()};
    auto const removed{instances_.RemoveAllSwap([now](FInstance const& instance) {
        return now >= instance.start_time + instance.settings.duration;
    })};
    if (removed > 0) {
        UpdateBounds();
        MarkRenderStateDirty();
        SetComponentTickEnabled(!instances_.IsEmpty());
    }
}

FPrimitiveSceneProxy* UEnergyBombRendererComponent::CreateSceneProxy() {
    if (instances_.IsEmpty() || !IsValid(material_)) {
        return nullptr;
    }

    TArray<FVector4f> rows;
    rows.Reserve(instances_.Num() * SandboxShaders::EnergyBomb::rows_per_bomb);
    for (auto const& instance : instances_) {
        auto const& settings{instance.settings};
        rows.Emplace(FVector3f{instance.local_centre},
                     settings.radius * settings.inner_size_multiplier);
        rows.Emplace(instance.start_time,
                     settings.duration,
                     settings.intensity,
                     settings.radius * settings.outer_wave_multiplier);
        rows.Emplace(settings.colour.R,
                     settings.colour.G,
                     settings.colour.B,
                     settings.inner_expansion_speed);
    }
    return new SandboxShaders::EnergyBomb::FSceneProxy{this, material_, MoveTemp(rows)};
}

FBoxSphereBounds UEnergyBombRendererComponent::CalcBounds(FTransform const& local_to_world) const {
    if (instances_.IsEmpty()) {
        return FBoxSphereBounds{local_to_world.GetLocation(), FVector::ZeroVector, 0.0};
    }

    FBox box{ForceInit};
    for (auto const& instance : instances_) {
        auto const centre{local_to_world.TransformPosition(instance.local_centre)};
        auto const extent{FVector{instance.settings.radius *
                                  FMath::Max(instance.settings.inner_size_multiplier,
                                             instance.settings.outer_wave_multiplier)}};
        box += centre - extent;
        box += centre + extent;
    }
    return FBoxSphereBounds{box};
}

void UEnergyBombRendererComponent::GetUsedMaterials(TArray<UMaterialInterface*>& out_materials,
                                                    bool get_debug_materials) const {
    if (IsValid(material_)) {
        out_materials.AddUnique(material_);
    }
}
