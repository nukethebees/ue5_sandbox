#include "SpaceGameRendering/SparkRendererComponent.h"

#include "SparkParticleBuffer.h"
#include <ioj/presentation/sparks.h>

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MeshDrawShaderBindings.h"
#include "MeshMaterialShader.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveViewRelevance.h"
#include "ProfilingDebugging/CountersTrace.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "RenderingThread.h"
#include "RenderResource.h"
#include "RHIResourceUtils.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"
#include "VertexFactory.h"

#include <memory_resource>

TRACE_DECLARE_INT_COUNTER(SandboxSparkRequested, TEXT("Sandbox/Sparks/Requested"));
TRACE_DECLARE_INT_COUNTER(SandboxSparkAdmitted, TEXT("Sandbox/Sparks/Admitted"));
TRACE_DECLARE_INT_COUNTER(SandboxSparkOverwritten, TEXT("Sandbox/Sparks/Overwritten"));
TRACE_DECLARE_INT_COUNTER(SandboxSparkDroppedBursts, TEXT("Sandbox/Sparks/DroppedBursts"));
TRACE_DECLARE_FLOAT_COUNTER(SandboxSparkSubmissionMs, TEXT("Sandbox/Sparks/SubmissionMs"));

namespace SpaceGame::Sparks::Private {

struct FRenderParameters {
    float effect_time{0.0f};
    FVector3f acceleration{FVector3f::ZeroVector};
    float maximum_draw_distance{0.0f};
    float minimum_thickness_pixels{0.0f};
    float maximum_thickness_pixels{0.0f};
    float maximum_length_pixels{0.0f};
    float latest_expiry_time{0.0f};
};

class FQuadVertexBuffer : public FVertexBuffer {
  public:
    void InitRHI(FRHICommandListBase& rhi_command_list) override {
        FVector2f const vertices[]{{-1.0f, -1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}, {1.0f, 1.0f}};
        VertexBufferRHI =
            UE::RHIResourceUtils::CreateVertexBufferFromArray(rhi_command_list,
                                                              TEXT("Sparks.QuadVertices"),
                                                              BUF_Static,
                                                              MakeConstArrayView(vertices));
    }
};

class FQuadIndexBuffer : public FIndexBuffer {
  public:
    void InitRHI(FRHICommandListBase& rhi_command_list) override {
        uint16 const indices[]{0, 2, 1, 1, 2, 3};
        IndexBufferRHI = UE::RHIResourceUtils::CreateIndexBufferFromArray(
            rhi_command_list, TEXT("Sparks.QuadIndices"), BUF_Static, MakeConstArrayView(indices));
    }
};

TGlobalResource<FQuadVertexBuffer> quad_vertex_buffer;
TGlobalResource<FQuadIndexBuffer> quad_index_buffer;

struct FBatchElementUserData final : public FOneFrameResource {
    FShaderResourceViewRHIRef particle_data_srv;
    FRenderParameters parameters;
};

class FSparkVertexFactoryShaderParameters final : public FVertexFactoryShaderParameters {
    DECLARE_TYPE_LAYOUT(FSparkVertexFactoryShaderParameters, NonVirtual);
  public:
    void Bind(FShaderParameterMap const& parameter_map) {
        particle_data_.Bind(parameter_map, TEXT("SparkParticleData"));
        effect_time_.Bind(parameter_map, TEXT("SparkEffectTime"));
        acceleration_.Bind(parameter_map, TEXT("SparkAcceleration"));
        maximum_draw_distance_.Bind(parameter_map, TEXT("SparkMaximumDrawDistance"));
        minimum_thickness_pixels_.Bind(parameter_map, TEXT("SparkMinimumThicknessPixels"));
        maximum_thickness_pixels_.Bind(parameter_map, TEXT("SparkMaximumThicknessPixels"));
        maximum_length_pixels_.Bind(parameter_map, TEXT("SparkMaximumLengthPixels"));
    }

    void GetElementShaderBindings(FSceneInterface const* scene,
                                  FSceneView const* view,
                                  FMeshMaterialShader const* shader,
                                  EVertexInputStreamType input_stream_type,
                                  ERHIFeatureLevel::Type feature_level,
                                  FVertexFactory const* vertex_factory,
                                  FMeshBatchElement const& batch_element,
                                  FMeshDrawSingleShaderBindings& shader_bindings,
                                  FVertexInputStreamArray& vertex_streams) const;
  private:
    LAYOUT_FIELD(FShaderResourceParameter, particle_data_);
    LAYOUT_FIELD(FShaderParameter, effect_time_);
    LAYOUT_FIELD(FShaderParameter, acceleration_);
    LAYOUT_FIELD(FShaderParameter, maximum_draw_distance_);
    LAYOUT_FIELD(FShaderParameter, minimum_thickness_pixels_);
    LAYOUT_FIELD(FShaderParameter, maximum_thickness_pixels_);
    LAYOUT_FIELD(FShaderParameter, maximum_length_pixels_);
};

IMPLEMENT_TYPE_LAYOUT(FSparkVertexFactoryShaderParameters);

class FSparkVertexFactory final : public FVertexFactory {
    DECLARE_VERTEX_FACTORY_TYPE(FSparkVertexFactory);
  public:
    explicit FSparkVertexFactory(ERHIFeatureLevel::Type const feature_level)
        : FVertexFactory{feature_level} {}

    void InitRHI(FRHICommandListBase& rhi_command_list) override {
        FVertexDeclarationElementList elements;
        elements.Add(AccessStreamComponent(
            FVertexStreamComponent{&quad_vertex_buffer, 0, sizeof(FVector2f), VET_Float2}, 0));
        InitDeclaration(elements);
    }

    static auto
        ShouldCompilePermutation(FVertexFactoryShaderPermutationParameters const& parameters)
            -> bool {
        auto const& material{parameters.MaterialParameters};
        auto const is_spark_material{material.MaterialDomain == MD_Surface &&
                                     material.BlendMode == BLEND_Additive &&
                                     material.ShadingModels.HasShadingModel(MSM_Unlit) &&
                                     material.bIsUsedWithParticleSprites};
        return IsFeatureLevelSupported(parameters.Platform, ERHIFeatureLevel::SM5) &&
               (is_spark_material || material.bIsSpecialEngineMaterial);
    }
};

void FSparkVertexFactoryShaderParameters::GetElementShaderBindings(
    FSceneInterface const* const scene,
    FSceneView const* const view,
    FMeshMaterialShader const* const shader,
    EVertexInputStreamType const input_stream_type,
    ERHIFeatureLevel::Type const feature_level,
    ::FVertexFactory const* const vertex_factory,
    FMeshBatchElement const& batch_element,
    FMeshDrawSingleShaderBindings& shader_bindings,
    FVertexInputStreamArray& vertex_streams) const {
    auto const* const user_data{static_cast<FBatchElementUserData const*>(batch_element.UserData)};
    check(user_data != nullptr);
    shader_bindings.Add(particle_data_, user_data->particle_data_srv);
    shader_bindings.Add(effect_time_, user_data->parameters.effect_time);
    shader_bindings.Add(acceleration_, user_data->parameters.acceleration);
    shader_bindings.Add(maximum_draw_distance_, user_data->parameters.maximum_draw_distance);
    shader_bindings.Add(minimum_thickness_pixels_, user_data->parameters.minimum_thickness_pixels);
    shader_bindings.Add(maximum_thickness_pixels_, user_data->parameters.maximum_thickness_pixels);
    shader_bindings.Add(maximum_length_pixels_, user_data->parameters.maximum_length_pixels);
}

IMPLEMENT_VERTEX_FACTORY_PARAMETER_TYPE(FSparkVertexFactory,
                                        SF_Vertex,
                                        FSparkVertexFactoryShaderParameters);
IMPLEMENT_VERTEX_FACTORY_TYPE(FSparkVertexFactory,
                              "/Plugin/SpaceGame/Private/Sparks/SparkVertexFactory.ush",
                              EVertexFactoryFlags::UsedWithMaterials);

class FSceneProxy final : public FPrimitiveSceneProxy {
  public:
    FSceneProxy(ioj::USparkRendererComponent const* const component,
                TSharedRef<FSparkParticleBuffer, ESPMode::ThreadSafe> particle_buffer,
                int32 const particle_count,
                UMaterialInterface const* const material,
                FRenderParameters const parameters)
        : FPrimitiveSceneProxy{component}
        , particle_buffer_{MoveTemp(particle_buffer)}
        , vertex_factory_{GetScene().GetFeatureLevel()}
        , material_render_proxy_{material->GetRenderProxy()}
        , material_relevance_{material->GetRelevance_Concurrent(GetScene().GetShaderPlatform())}
        , parameters_{parameters}
        , particle_count_{particle_count} {
        bWillEverBeLit = false;
        bIsAlwaysVisible = true;
        BeginInitResource(&vertex_factory_);
    }

    ~FSceneProxy() override { vertex_factory_.ReleaseResource(); }

    void GetDynamicMeshElements(TArray<FSceneView const*> const& views,
                                FSceneViewFamily const& view_family,
                                uint32 const visibility_map,
                                FMeshElementCollector& collector) const override {
        QUICK_SCOPE_CYCLE_COUNTER(STAT_SparkSceneProxy_GetDynamicMeshElements);
        CSV_SCOPED_TIMING_STAT_EXCLUSIVE(SparkSubmit);
        auto const particle_srv{particle_buffer_->srv()};
        if (!particle_srv.IsValid() || particle_count_ <= 0 ||
            parameters_.effect_time >= parameters_.latest_expiry_time) {
            return;
        }

        auto const view_count{views.Num()};
        for (int32 view_index{0}; view_index < view_count; ++view_index) {
            if ((visibility_map & (1u << view_index)) == 0) {
                continue;
            }
            auto& user_data{collector.AllocateOneFrameResource<FBatchElementUserData>()};
            user_data.particle_data_srv = particle_srv;
            user_data.parameters = parameters_;

            auto& mesh{collector.AllocateMesh()};
            mesh.VertexFactory = &vertex_factory_;
            mesh.MaterialRenderProxy = material_render_proxy_;
            mesh.Type = PT_TriangleList;
            mesh.DepthPriorityGroup = SDPG_World;
            mesh.CastShadow = false;
            mesh.bUseAsOccluder = false;
            mesh.bCanApplyViewModeOverrides = false;
            mesh.bDisableBackfaceCulling = true;

            auto& element{mesh.Elements[0]};
            element.IndexBuffer = &quad_index_buffer;
            element.FirstIndex = 0;
            element.NumPrimitives = 2;
            element.NumInstances = particle_count_;
            element.MinVertexIndex = 0;
            element.MaxVertexIndex = 3;
            element.PrimitiveUniformBuffer = GetUniformBuffer();
            element.UserData = &user_data;
            collector.AddMesh(view_index, mesh);
        }
    }

    auto GetViewRelevance(FSceneView const* const view) const -> FPrimitiveViewRelevance override {
        FPrimitiveViewRelevance relevance;
        relevance.bDrawRelevance = IsShown(view);
        relevance.bDynamicRelevance = true;
        relevance.bShadowRelevance = false;
        relevance.bRenderInMainPass = ShouldRenderInMainPass();
        material_relevance_.SetPrimitiveViewRelevance(relevance);
        relevance.bVelocityRelevance = false;
        return relevance;
    }

    auto CanBeOccluded() const -> bool override { return !material_relevance_.bDisableDepthTest; }
    auto GetMemoryFootprint() const -> uint32 override {
        return sizeof(*this) + FPrimitiveSceneProxy::GetAllocatedSize();
    }
    auto GetTypeHash() const -> SIZE_T override {
        static size_t unique_pointer;
        return reinterpret_cast<size_t>(&unique_pointer);
    }

    void update(FRHICommandListImmediate& rhi_command_list,
                std::pmr::vector<ioj::presentation::GpuSparkBurst>&& gpu_bursts,
                std::pmr::vector<uint32>&& selection_indices,
                bool const clear,
                FRenderParameters const parameters) {
        check(IsInRenderingThread());
        if (clear) {
            particle_buffer_->clear(rhi_command_list);
        }
        particle_buffer_->expand(
            rhi_command_list, MoveTemp(gpu_bursts), MoveTemp(selection_indices));
        parameters_ = parameters;
    }
  private:
    TSharedRef<FSparkParticleBuffer, ESPMode::ThreadSafe> particle_buffer_;
    FSparkVertexFactory vertex_factory_;
    FMaterialRenderProxy const* material_render_proxy_;
    FMaterialRelevance material_relevance_;
    FRenderParameters parameters_;
    int32 particle_count_{0};
};

auto make_parameters(ioj::USparkRendererComponent const& component,
                     ioj::presentation::SparkRendererSettings const& settings,
                     float const effect_time,
                     float const latest_expiry_time) -> FRenderParameters {
    auto const local_acceleration{
        FVector3f{component.GetComponentTransform().InverseTransformVector(FVector{
            settings.acceleration.x(), settings.acceleration.y(), settings.acceleration.z()})}};
    return {
        .effect_time = effect_time,
        .acceleration = local_acceleration,
        .maximum_draw_distance = settings.maximum_draw_distance,
        .minimum_thickness_pixels = settings.minimum_thickness_pixels,
        .maximum_thickness_pixels = settings.maximum_thickness_pixels,
        .maximum_length_pixels = settings.maximum_length_pixels,
        .latest_expiry_time = latest_expiry_time,
    };
}

void emit_debug_burst(TArray<FString> const& arguments, UWorld* const world) {
    if (!IsValid(world)) {
        return;
    }
    for (TObjectIterator<ioj::USparkRendererComponent> iterator; iterator; ++iterator) {
        auto& renderer{**iterator};
        if (renderer.GetWorld() != world || !renderer.IsRegistered()) {
            continue;
        }
        auto const location{FVector3f{
            world->GetFirstPlayerController()
                ? world->GetFirstPlayerController()->PlayerCameraManager->GetCameraLocation() +
                      world->GetFirstPlayerController()
                              ->PlayerCameraManager->GetActorForwardVector() *
                          1000.0f
                : FVector::ZeroVector}};
        auto const capacity{renderer.get_capacity()};
        auto const particles_per_burst{
            arguments.IsValidIndex(0) ? FMath::Clamp(FCString::Atoi(*arguments[0]), 1, capacity)
                                      : 256};
        auto const burst_count{arguments.IsValidIndex(1)
                                   ? FMath::Clamp(FCString::Atoi(*arguments[1]), 1, capacity)
                                   : 1};
        auto const lifetime{arguments.IsValidIndex(2)
                                ? FMath::Max(FCString::Atof(*arguments[2]), UE_SMALL_NUMBER)
                                : 0.8f};
        if (!FMath::IsFinite(lifetime)) {
            UE_LOG(LogConsoleResponse, Warning, TEXT("Spark lifetime must be finite."));
            return;
        }

        TArray<ioj::presentation::SparkBurst> bursts;
        bursts.Reserve(burst_count);
        for (int32 burst_index{0}; burst_index < burst_count; ++burst_index) {
            bursts.Add({
                .emission = {.location = ioj::Vector3f{location},
                             .direction = {0.f, 0.f, 1.f},
                             .colour = {1.f, 0.35f, 0.05f},
                             .seed = 0x51a7c0deu + static_cast<uint32>(burst_index)},
                .style = {.count = particles_per_burst,
                          .speed = {2000.0f, 8000.0f},
                          .lifetime = {lifetime, lifetime},
                          .size = {5.0f, 15.0f},
                          .intensity = 30.0f,
                          .spread_angle_degrees = 180.0f,
                          .streak_time = 0.03f},
            });
        }
        renderer.submit_bursts({bursts.GetData(), static_cast<std::size_t>(bursts.Num())},
                               renderer.get_effect_time());
        return;
    }
}

FAutoConsoleCommandWithWorldAndArgs debug_burst_command{
    TEXT("sg.Sparks.DebugBurst"),
    TEXT("Emits fixed-seed sparks in front of the player camera. Arguments: "
         "[particles_per_burst=256] [burst_count=1] [lifetime=0.8]."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&emit_debug_burst)};

} // namespace SpaceGame::Sparks::Private

namespace ioj {
USparkRendererComponent::USparkRendererComponent()
    : pending_gpu_batches_{*std::pmr::new_delete_resource()} {
    PrimaryComponentTick.bCanEverTick = false;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCastShadow(false);
    bCastDynamicShadow = false;
    bCastStaticShadow = false;
    CanCharacterStepUpOn = ECB_No;

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> const material{
        TEXT("/SandboxShaders/GpuStarfield/M_GpuStarfield.M_GpuStarfield")};
    if (material.Succeeded()) {
        material_ = material.Object;
    }
}

void USparkRendererComponent::initialise(presentation::SparkRendererSettings const& settings) {
    settings_ = presentation::normalize_spark_renderer_settings(settings);
    storage_.reset(settings_.capacity);
    particle_buffer_ = MakeShared<FSparkParticleBuffer, ESPMode::ThreadSafe>();
    ENQUEUE_RENDER_COMMAND(InitialiseSparkParticles)(
        [buffer = particle_buffer_,
         capacity = settings_.capacity](FRHICommandListImmediate& command_list) {
            buffer->initialise(command_list, capacity);
        });
    pending_gpu_batches_.clear();
    last_submission_upload_bytes_ = 0;
    effect_time_ = 0.0f;
    clear_pending_ = false;
    UpdateBounds();
    MarkRenderStateDirty();
}

void USparkRendererComponent::clear_sparks() {
    storage_.clear();
    pending_gpu_batches_.clear();
    last_submission_upload_bytes_ = 0;
    effect_time_ = 0.0f;
    clear_pending_ = true;
    MarkRenderDynamicDataDirty();
}

auto USparkRendererComponent::submit_bursts(std::span<presentation::SparkBurst const> bursts,
                                            float const effect_time,
                                            int64 const dropped_bursts)
    -> presentation::SparkSubmissionResult {
    check(IsInGameThread());
    TRACE_CPUPROFILER_EVENT_SCOPE(Sandbox::USparkRendererComponent::submit_bursts);
    auto const transform{GetComponentTransform()};
    if (!bursts.empty() && !transform.Equals(FTransform::Identity, 0.0)) {
        local_bursts_.Reset();
        local_bursts_.Append(bursts.data(), static_cast<int32>(bursts.size()));
        for (auto& burst : local_bursts_) {
            auto& emission{burst.emission};
            emission.location = Vector3f{transform.InverseTransformPosition(
                FVector{emission.location.x(), emission.location.y(), emission.location.z()})};
            emission.direction = Vector3f{transform.InverseTransformVectorNoScale(
                FVector{emission.direction.x(), emission.direction.y(), emission.direction.z()})};
        }
        bursts = {local_bursts_.GetData(), static_cast<std::size_t>(local_bursts_.Num())};
    }

    auto const submission_start_cycles{FPlatformTime::Cycles64()};
    effect_time_ = effect_time;
    auto const before{pending_gpu_batches_.upload_bytes()};
    auto const result{storage_.append_bursts(bursts, effect_time, pending_gpu_batches_)};
    last_submission_upload_bytes_ =
        static_cast<int32>(pending_gpu_batches_.upload_bytes() - before);
    MarkRenderDynamicDataDirty();
    auto const submission_milliseconds{
        FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - submission_start_cycles)};
    TRACE_COUNTER_SET(SandboxSparkRequested, result.requested);
    TRACE_COUNTER_SET(SandboxSparkAdmitted, result.admitted);
    TRACE_COUNTER_SET(SandboxSparkOverwritten, result.replaced_slots);
    TRACE_COUNTER_SET(SandboxSparkDroppedBursts, dropped_bursts);
    TRACE_COUNTER_SET(SandboxSparkSubmissionMs, submission_milliseconds);
    return result;
}

FPrimitiveSceneProxy* USparkRendererComponent::CreateSceneProxy() {
    if (!IsValid(material_) || storage_.capacity() == 0 || !particle_buffer_) {
        return nullptr;
    }
    return new SpaceGame::Sparks::Private::FSceneProxy{
        this,
        particle_buffer_.ToSharedRef(),
        storage_.capacity(),
        material_,
        SpaceGame::Sparks::Private::make_parameters(
            *this, settings_, effect_time_, storage_.latest_expiry_time())};
}

FBoxSphereBounds USparkRendererComponent::CalcBounds(FTransform const& local_to_world) const {
    auto const radius{static_cast<double>(FMath::Max(settings_.maximum_draw_distance, 1.0f))};
    return FBoxSphereBounds{FVector::ZeroVector, FVector{radius}, radius}.TransformBy(
        local_to_world);
}

void USparkRendererComponent::SendRenderDynamicData_Concurrent() {
    Super::SendRenderDynamicData_Concurrent();
    if (SceneProxy == nullptr) {
        return;
    }

    auto const parameters{SpaceGame::Sparks::Private::make_parameters(
        *this, settings_, effect_time_, storage_.latest_expiry_time())};
    auto gpu_bursts{std::move(pending_gpu_batches_.bursts)};
    auto selection_indices{std::move(pending_gpu_batches_.selection_indices)};
    auto const clear{clear_pending_};
    clear_pending_ = false;
    auto* const scene_proxy{static_cast<SpaceGame::Sparks::Private::FSceneProxy*>(SceneProxy)};
    ENQUEUE_RENDER_COMMAND(UpdateSparkRenderer)
    ([scene_proxy,
      gpu_bursts = MoveTemp(gpu_bursts),
      selection_indices = MoveTemp(selection_indices),
      clear,
      parameters](FRHICommandListImmediate& command_list) mutable {
        scene_proxy->update(
            command_list, MoveTemp(gpu_bursts), MoveTemp(selection_indices), clear, parameters);
    });
}

void USparkRendererComponent::GetUsedMaterials(TArray<UMaterialInterface*>& out_materials,
                                               bool const get_debug_materials) const {
    if (IsValid(material_)) {
        out_materials.AddUnique(material_);
    }
}

} // namespace ioj
