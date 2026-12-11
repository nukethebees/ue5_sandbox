#include "SandboxShaders/GpuStarfield/GpuStarfieldComponent.h"

#include "Engine/Engine.h"
#include "GlobalShader.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MeshDrawShaderBindings.h"
#include "MeshMaterialShader.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveViewRelevance.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderingThread.h"
#include "RenderResource.h"
#include "RHIResourceUtils.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "ShaderParameterStruct.h"
#include "StaticMeshResources.h"
#include "UObject/ConstructorHelpers.h"
#include "VertexFactory.h"

DEFINE_LOG_CATEGORY_STATIC(LogGpuStarfield, Log, All);

namespace {
constexpr float base_starfield_radius{100000000.0f};
constexpr float base_star_size{50000.0f};

struct FGpuStarfieldRenderParameters {
    float starfield_radius{0.0f};
    float global_star_size{0.0f};
    float global_brightness{0.0f};
    float star_colour_variation_strength{0.0f};
    float bright_star_size_multiplier{1.0f};
    float bright_star_brightness_multiplier{1.0f};
    float parallax_strength{0.0f};
    float bright_star_shape_strength{0.0f};
    float twinkle_strength{0.0f};
    float twinkle_speed{0.0f};
    float dust_lane_strength{0.0f};
    float dust_lane_width_degrees{0.0f};
    float dust_lane_irregularity{0.0f};
    float galactic_haze_strength{0.0f};
    float galactic_haze_width_degrees{0.0f};
    FVector3f galactic_haze_colour{FVector3f::ZeroVector};
    float galactic_core_strength{0.0f};
    float galactic_core_width_degrees{0.0f};
    FVector3f galactic_core_colour{FVector3f::ZeroVector};
    float nebular_knot_strength{0.0f};
    float nebular_knot_size_degrees{0.0f};
    FVector3f nebular_knot_colour{FVector3f::ZeroVector};
    float render_haze{0.0f};
};

auto make_render_parameters(ioj::starfield::Settings const& settings,
                            ioj::FGpuStarfieldColours const& colours)
    -> FGpuStarfieldRenderParameters {
    auto const& star{settings.star};
    auto const& bright_star{settings.bright_star};
    auto const& twinkle{settings.twinkle};
    auto const& dust_lane{settings.dust_lane};
    auto const& galactic_haze{settings.galactic_haze};
    auto const& galactic_core{settings.galactic_core};
    auto const& nebular_knot{settings.nebular_knot};
    return {
        .starfield_radius = base_starfield_radius * star.scale,
        .global_star_size = base_star_size * star.scale * star.size_multiplier,
        .global_brightness = star.global_brightness,
        .star_colour_variation_strength = star.colour_variation_strength,
        .bright_star_size_multiplier = bright_star.size_multiplier,
        .bright_star_brightness_multiplier = bright_star.brightness_multiplier,
        .parallax_strength = star.parallax_strength,
        .bright_star_shape_strength = bright_star.shape_strength,
        .twinkle_strength = twinkle.strength,
        .twinkle_speed = twinkle.speed,
        .dust_lane_strength = dust_lane.strength,
        .dust_lane_width_degrees = dust_lane.width_degrees,
        .dust_lane_irregularity = dust_lane.irregularity,
        .galactic_haze_strength = galactic_haze.strength,
        .galactic_haze_width_degrees = galactic_haze.width_degrees,
        .galactic_haze_colour = {colours.galactic_haze.R,
                                 colours.galactic_haze.G,
                                 colours.galactic_haze.B},
        .galactic_core_strength = galactic_core.strength,
        .galactic_core_width_degrees = galactic_core.width_degrees,
        .galactic_core_colour = {colours.galactic_core.R,
                                 colours.galactic_core.G,
                                 colours.galactic_core.B},
        .nebular_knot_strength = nebular_knot.strength,
        .nebular_knot_size_degrees = nebular_knot.size_degrees,
        .nebular_knot_colour = {colours.nebular_knot.R,
                                colours.nebular_knot.G,
                                colours.nebular_knot.B},
    };
}

class FGpuStarfieldQuadVertexBuffer : public FVertexBuffer {
  public:
    void InitRHI(FRHICommandListBase& rhi_command_list) override {
        FVector2f const vertices[]{
            {-1.0f, -1.0f},
            {1.0f, -1.0f},
            {-1.0f, 1.0f},
            {1.0f, 1.0f},
        };
        VertexBufferRHI =
            UE::RHIResourceUtils::CreateVertexBufferFromArray(rhi_command_list,
                                                              TEXT("GpuStarfield.QuadVertices"),
                                                              BUF_Static,
                                                              MakeConstArrayView(vertices));
    }
};

class FGpuStarfieldQuadIndexBuffer : public FIndexBuffer {
  public:
    void InitRHI(FRHICommandListBase& rhi_command_list) override {
        uint16 const indices[]{0, 2, 1, 1, 2, 3};
        IndexBufferRHI =
            UE::RHIResourceUtils::CreateIndexBufferFromArray(rhi_command_list,
                                                             TEXT("GpuStarfield.QuadIndices"),
                                                             BUF_Static,
                                                             MakeConstArrayView(indices));
    }
};

TGlobalResource<FGpuStarfieldQuadVertexBuffer> gpu_starfield_quad_vertex_buffer;
TGlobalResource<FGpuStarfieldQuadIndexBuffer> gpu_starfield_quad_index_buffer;

struct FGpuStarfieldBatchElementUserData final : public FOneFrameResource {
    FShaderResourceViewRHIRef star_data_srv;
    FGpuStarfieldRenderParameters parameters;
};

class FGpuStarfieldVertexFactoryShaderParameters final : public FVertexFactoryShaderParameters {
    DECLARE_TYPE_LAYOUT(FGpuStarfieldVertexFactoryShaderParameters, NonVirtual);
  public:
    void Bind(FShaderParameterMap const& parameter_map) {
        star_data_.Bind(parameter_map, TEXT("GpuStarfieldStarData"));
        starfield_radius_.Bind(parameter_map, TEXT("GpuStarfieldRadius"));
        global_star_size_.Bind(parameter_map, TEXT("GpuStarfieldGlobalStarSize"));
        global_brightness_.Bind(parameter_map, TEXT("GpuStarfieldGlobalBrightness"));
        star_colour_variation_strength_.Bind(parameter_map,
                                             TEXT("GpuStarfieldColourVariationStrength"));
        bright_star_size_multiplier_.Bind(parameter_map,
                                          TEXT("GpuStarfieldBrightStarSizeMultiplier"));
        bright_star_brightness_multiplier_.Bind(parameter_map,
                                                TEXT("GpuStarfieldBrightStarBrightnessMultiplier"));
        parallax_strength_.Bind(parameter_map, TEXT("GpuStarfieldParallaxStrength"));
        bright_star_shape_strength_.Bind(parameter_map,
                                         TEXT("GpuStarfieldBrightStarShapeStrength"));
        twinkle_strength_.Bind(parameter_map, TEXT("GpuStarfieldTwinkleStrength"));
        twinkle_speed_.Bind(parameter_map, TEXT("GpuStarfieldTwinkleSpeed"));
        dust_lane_strength_.Bind(parameter_map, TEXT("GpuStarfieldDustLaneStrength"));
        dust_lane_width_degrees_.Bind(parameter_map, TEXT("GpuStarfieldDustLaneWidthDegrees"));
        dust_lane_irregularity_.Bind(parameter_map, TEXT("GpuStarfieldDustLaneIrregularity"));
        galactic_haze_strength_.Bind(parameter_map, TEXT("GpuStarfieldGalacticHazeStrength"));
        galactic_haze_width_degrees_.Bind(parameter_map,
                                          TEXT("GpuStarfieldGalacticHazeWidthDegrees"));
        galactic_haze_colour_.Bind(parameter_map, TEXT("GpuStarfieldGalacticHazeColour"));
        galactic_core_strength_.Bind(parameter_map, TEXT("GpuStarfieldGalacticCoreStrength"));
        galactic_core_width_degrees_.Bind(parameter_map,
                                          TEXT("GpuStarfieldGalacticCoreWidthDegrees"));
        galactic_core_colour_.Bind(parameter_map, TEXT("GpuStarfieldGalacticCoreColour"));
        nebular_knot_strength_.Bind(parameter_map, TEXT("GpuStarfieldNebularKnotStrength"));
        nebular_knot_size_degrees_.Bind(parameter_map, TEXT("GpuStarfieldNebularKnotSizeDegrees"));
        nebular_knot_colour_.Bind(parameter_map, TEXT("GpuStarfieldNebularKnotColour"));
        render_haze_.Bind(parameter_map, TEXT("GpuStarfieldRenderHaze"));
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
    LAYOUT_FIELD(FShaderResourceParameter, star_data_);
    LAYOUT_FIELD(FShaderParameter, starfield_radius_);
    LAYOUT_FIELD(FShaderParameter, global_star_size_);
    LAYOUT_FIELD(FShaderParameter, global_brightness_);
    LAYOUT_FIELD(FShaderParameter, star_colour_variation_strength_);
    LAYOUT_FIELD(FShaderParameter, bright_star_size_multiplier_);
    LAYOUT_FIELD(FShaderParameter, bright_star_brightness_multiplier_);
    LAYOUT_FIELD(FShaderParameter, parallax_strength_);
    LAYOUT_FIELD(FShaderParameter, bright_star_shape_strength_);
    LAYOUT_FIELD(FShaderParameter, twinkle_strength_);
    LAYOUT_FIELD(FShaderParameter, twinkle_speed_);
    LAYOUT_FIELD(FShaderParameter, dust_lane_strength_);
    LAYOUT_FIELD(FShaderParameter, dust_lane_width_degrees_);
    LAYOUT_FIELD(FShaderParameter, dust_lane_irregularity_);
    LAYOUT_FIELD(FShaderParameter, galactic_haze_strength_);
    LAYOUT_FIELD(FShaderParameter, galactic_haze_width_degrees_);
    LAYOUT_FIELD(FShaderParameter, galactic_haze_colour_);
    LAYOUT_FIELD(FShaderParameter, galactic_core_strength_);
    LAYOUT_FIELD(FShaderParameter, galactic_core_width_degrees_);
    LAYOUT_FIELD(FShaderParameter, galactic_core_colour_);
    LAYOUT_FIELD(FShaderParameter, nebular_knot_strength_);
    LAYOUT_FIELD(FShaderParameter, nebular_knot_size_degrees_);
    LAYOUT_FIELD(FShaderParameter, nebular_knot_colour_);
    LAYOUT_FIELD(FShaderParameter, render_haze_);
};

IMPLEMENT_TYPE_LAYOUT(FGpuStarfieldVertexFactoryShaderParameters);

class FGpuStarfieldVertexFactory final : public FVertexFactory {
    DECLARE_VERTEX_FACTORY_TYPE(FGpuStarfieldVertexFactory);
  public:
    explicit FGpuStarfieldVertexFactory(ERHIFeatureLevel::Type const feature_level)
        : FVertexFactory{feature_level} {}

    void InitRHI(FRHICommandListBase& rhi_command_list) override {
        FVertexDeclarationElementList elements;
        elements.Add(AccessStreamComponent(
            FVertexStreamComponent{
                &gpu_starfield_quad_vertex_buffer, 0, sizeof(FVector2f), VET_Float2},
            0));
        InitDeclaration(elements);
    }

    static auto
        ShouldCompilePermutation(FVertexFactoryShaderPermutationParameters const& parameters)
            -> bool {
        auto const& material{parameters.MaterialParameters};
        auto const is_starfield_material{material.MaterialDomain == MD_Surface &&
                                         material.BlendMode == BLEND_Additive &&
                                         material.ShadingModels.HasShadingModel(MSM_Unlit) &&
                                         material.bIsUsedWithParticleSprites};
        return IsFeatureLevelSupported(parameters.Platform, ERHIFeatureLevel::SM5) &&
               (is_starfield_material || material.bIsSpecialEngineMaterial);
    }

    static void
        ModifyCompilationEnvironment(FVertexFactoryShaderPermutationParameters const& parameters,
                                     FShaderCompilerEnvironment& environment) {
        FVertexFactory::ModifyCompilationEnvironment(parameters, environment);
    }
};

void FGpuStarfieldVertexFactoryShaderParameters::GetElementShaderBindings(
    FSceneInterface const* const scene,
    FSceneView const* const view,
    FMeshMaterialShader const* const shader,
    EVertexInputStreamType const input_stream_type,
    ERHIFeatureLevel::Type const feature_level,
    FVertexFactory const* const vertex_factory,
    FMeshBatchElement const& batch_element,
    FMeshDrawSingleShaderBindings& shader_bindings,
    FVertexInputStreamArray& vertex_streams) const {
    auto const* const user_data{
        static_cast<FGpuStarfieldBatchElementUserData const*>(batch_element.UserData)};
    check(user_data != nullptr);

    shader_bindings.Add(star_data_, user_data->star_data_srv);
    shader_bindings.Add(starfield_radius_, user_data->parameters.starfield_radius);
    shader_bindings.Add(global_star_size_, user_data->parameters.global_star_size);
    shader_bindings.Add(global_brightness_, user_data->parameters.global_brightness);
    shader_bindings.Add(star_colour_variation_strength_,
                        user_data->parameters.star_colour_variation_strength);
    shader_bindings.Add(bright_star_size_multiplier_,
                        user_data->parameters.bright_star_size_multiplier);
    shader_bindings.Add(bright_star_brightness_multiplier_,
                        user_data->parameters.bright_star_brightness_multiplier);
    shader_bindings.Add(parallax_strength_, user_data->parameters.parallax_strength);
    shader_bindings.Add(bright_star_shape_strength_,
                        user_data->parameters.bright_star_shape_strength);
    shader_bindings.Add(twinkle_strength_, user_data->parameters.twinkle_strength);
    shader_bindings.Add(twinkle_speed_, user_data->parameters.twinkle_speed);
    shader_bindings.Add(dust_lane_strength_, user_data->parameters.dust_lane_strength);
    shader_bindings.Add(dust_lane_width_degrees_, user_data->parameters.dust_lane_width_degrees);
    shader_bindings.Add(dust_lane_irregularity_, user_data->parameters.dust_lane_irregularity);
    shader_bindings.Add(galactic_haze_strength_, user_data->parameters.galactic_haze_strength);
    shader_bindings.Add(galactic_haze_width_degrees_,
                        user_data->parameters.galactic_haze_width_degrees);
    shader_bindings.Add(galactic_haze_colour_, user_data->parameters.galactic_haze_colour);
    shader_bindings.Add(galactic_core_strength_, user_data->parameters.galactic_core_strength);
    shader_bindings.Add(galactic_core_width_degrees_,
                        user_data->parameters.galactic_core_width_degrees);
    shader_bindings.Add(galactic_core_colour_, user_data->parameters.galactic_core_colour);
    shader_bindings.Add(nebular_knot_strength_, user_data->parameters.nebular_knot_strength);
    shader_bindings.Add(nebular_knot_size_degrees_,
                        user_data->parameters.nebular_knot_size_degrees);
    shader_bindings.Add(nebular_knot_colour_, user_data->parameters.nebular_knot_colour);
    shader_bindings.Add(render_haze_, user_data->parameters.render_haze);
}

IMPLEMENT_VERTEX_FACTORY_PARAMETER_TYPE(FGpuStarfieldVertexFactory,
                                        SF_Vertex,
                                        FGpuStarfieldVertexFactoryShaderParameters);

IMPLEMENT_VERTEX_FACTORY_TYPE(
    FGpuStarfieldVertexFactory,
    "/Plugin/SandboxShaders/Private/GpuStarfield/GpuStarfieldVertexFactory.ush",
    EVertexFactoryFlags::UsedWithMaterials);

class FGpuStarfieldGenerationCS final : public FGlobalShader {
  public:
    DECLARE_GLOBAL_SHADER(FGpuStarfieldGenerationCS);
    SHADER_USE_PARAMETER_STRUCT(FGpuStarfieldGenerationCS, FGlobalShader);

    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
    SHADER_PARAMETER(uint32, StarCount)
    SHADER_PARAMETER(uint32, RandomSeed)
    SHADER_PARAMETER(float, BandStrength)
    SHADER_PARAMETER(float, BandWidthDegrees)
    SHADER_PARAMETER(float, ClusterStrength)
    SHADER_PARAMETER(float, ClusterWidthDegrees)
    SHADER_PARAMETER(float, DustStrength)
    SHADER_PARAMETER(float, DustWidthDegrees)
    SHADER_PARAMETER(float, DustIrregularity)
    SHADER_PARAMETER(float, BrightStarFraction)
    SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<FGpuStarfieldStarData>, Stars)
    END_SHADER_PARAMETER_STRUCT()

    static auto ShouldCompilePermutation(FGlobalShaderPermutationParameters const& parameters)
        -> bool {
        return IsFeatureLevelSupported(parameters.Platform, ERHIFeatureLevel::SM5);
    }
};

IMPLEMENT_GLOBAL_SHADER(FGpuStarfieldGenerationCS,
                        "/Plugin/SandboxShaders/Private/GpuStarfield/GpuStarfieldGeneration.usf",
                        "generate_stars_cs",
                        SF_Compute);

void generate_stars(FRHICommandListImmediate& command_list,
                    ioj::starfield::Settings const& settings,
                    TRefCountPtr<FRDGPooledBuffer>& star_buffer) {
    FRDGBuilder graph{command_list};
    auto const count{settings.generation.star_count};
    // FGpuStarfieldStarData contains a float3 direction and five scalar attributes.
    auto const buffer{
        graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(8 * sizeof(float), count),
                           TEXT("GpuStarfield.StarData"))};
    auto* const parameters{graph.AllocParameters<FGpuStarfieldGenerationCS::FParameters>()};
    parameters->StarCount = count;
    parameters->RandomSeed = static_cast<uint32>(settings.generation.random_seed);
    parameters->BandStrength = settings.galactic_band.strength;
    parameters->BandWidthDegrees = settings.galactic_band.width_degrees;
    parameters->ClusterStrength = settings.stellar_cluster.strength;
    parameters->ClusterWidthDegrees = settings.stellar_cluster.width_degrees;
    parameters->DustStrength = settings.dust_lane.strength;
    parameters->DustWidthDegrees = settings.dust_lane.width_degrees;
    parameters->DustIrregularity = settings.dust_lane.irregularity;
    parameters->BrightStarFraction = settings.bright_star.fraction;
    parameters->Stars = graph.CreateUAV(buffer);

    TShaderMapRef<FGpuStarfieldGenerationCS> const shader{GetGlobalShaderMap(GMaxRHIFeatureLevel)};
    FComputeShaderUtils::AddPass(graph,
                                 RDG_EVENT_NAME("GpuStarfield.Generate %d stars", count),
                                 shader,
                                 parameters,
                                 FComputeShaderUtils::GetGroupCount(count, 64));
    graph.QueueBufferExtraction(buffer, &star_buffer, ERHIAccess::SRVMask);
    graph.Execute();
}

class FGpuStarfieldSceneProxy final : public FPrimitiveSceneProxy {
  public:
    FGpuStarfieldSceneProxy(ioj::UGpuStarfieldComponent const* const component,
                            UMaterialInterface const* const material,
                            FGpuStarfieldRenderParameters const parameters)
        : FPrimitiveSceneProxy{component}
        , vertex_factory_{GetScene().GetFeatureLevel()}
        , material_render_proxy_{material->GetRenderProxy()}
        , material_relevance_{material->GetRelevance_Concurrent(GetScene().GetShaderPlatform())}
        , parameters_{parameters}
        , star_count_{component->settings().generation.star_count} {
        bWillEverBeLit = false;
        bIsAlwaysVisible = true;
        ENQUEUE_RENDER_COMMAND(GenerateGpuStarfield)(
            [this, settings = component->settings()](FRHICommandListImmediate& command_list) {
                generate_stars(command_list, settings, star_buffer_);
            });
        BeginInitResource(&vertex_factory_);
    }

    ~FGpuStarfieldSceneProxy() override { vertex_factory_.ReleaseResource(); }

    void GetDynamicMeshElements(TArray<FSceneView const*> const& views,
                                FSceneViewFamily const& view_family,
                                uint32 const visibility_map,
                                FMeshElementCollector& collector) const override {
        QUICK_SCOPE_CYCLE_COUNTER(STAT_GpuStarfieldSceneProxy_GetDynamicMeshElements);
        CSV_SCOPED_TIMING_STAT_EXCLUSIVE(GpuStarfieldSubmit);

        if (!star_buffer_.IsValid()) {
            return;
        }

        auto const view_count{views.Num()};
        for (int32 view_index{0}; view_index < view_count; ++view_index) {
            if ((visibility_map & (1u << view_index)) == 0) {
                continue;
            }

            auto const add_quad_draw = [&](int32 const instance_count, bool const render_haze) {
                auto& user_data{
                    collector.AllocateOneFrameResource<FGpuStarfieldBatchElementUserData>()};
                user_data.star_data_srv = star_buffer_->GetSRV();
                user_data.parameters = parameters_;
                user_data.parameters.render_haze = render_haze ? 1.0f : 0.0f;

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
                element.IndexBuffer = &gpu_starfield_quad_index_buffer;
                element.FirstIndex = 0;
                element.NumPrimitives = 2;
                element.NumInstances = instance_count;
                element.MinVertexIndex = 0;
                element.MaxVertexIndex = 3;
                element.PrimitiveUniformBuffer = GetUniformBuffer();
                element.UserData = &user_data;

                collector.AddMesh(view_index, mesh);
            };

            if (parameters_.galactic_haze_strength > 0.0f) {
                add_quad_draw(1, true);
            }
            add_quad_draw(star_count_, false);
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
        return sizeof(*this) + GetAllocatedSize();
    }

    auto GetAllocatedSize() const -> uint32 { return FPrimitiveSceneProxy::GetAllocatedSize(); }

    auto GetTypeHash() const -> SIZE_T override {
        static size_t unique_pointer;
        return reinterpret_cast<size_t>(&unique_pointer);
    }

    void set_parameters_render_thread(FGpuStarfieldRenderParameters const parameters) {
        check(IsInRenderingThread());
        parameters_ = parameters;
    }
  private:
    TRefCountPtr<FRDGPooledBuffer> star_buffer_;
    FGpuStarfieldVertexFactory vertex_factory_;
    FMaterialRenderProxy const* material_render_proxy_;
    FMaterialRelevance material_relevance_;
    FGpuStarfieldRenderParameters parameters_;
    int32 star_count_{0};
};
}

namespace ioj {
UGpuStarfieldComponent::UGpuStarfieldComponent() {
    PrimaryComponentTick.bCanEverTick = false;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCastShadow(false);
    bCastDynamicShadow = false;
    bCastStaticShadow = false;
    CanCharacterStepUpOn = ECB_No;

#if WITH_EDITOR
    bSelectable = false;
#endif

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> const material{
        TEXT("/SandboxShaders/GpuStarfield/M_GpuStarfield.M_GpuStarfield")};
    if (material.Succeeded()) {
        material_ = material.Object;
    }
}

void UGpuStarfieldComponent::apply_settings(starfield::Settings const& settings,
                                            FGpuStarfieldColours const& colours) {
    auto const& generation{settings.generation};
    auto const& star{settings.star};
    auto const& galactic_band{settings.galactic_band};
    auto const& stellar_cluster{settings.stellar_cluster};
    auto const& dust_lane{settings.dust_lane};
    auto const& bright_star{settings.bright_star};
    auto const& twinkle{settings.twinkle};
    auto const& galactic_haze{settings.galactic_haze};
    auto const& galactic_core{settings.galactic_core};
    auto const& nebular_knot{settings.nebular_knot};

    auto const structural_change{
        !has_settings_ || settings_.generation != generation ||
        settings_.galactic_band != galactic_band || settings_.stellar_cluster != stellar_cluster ||
        settings_.dust_lane != dust_lane || settings_.bright_star.fraction != bright_star.fraction};
    auto const bounds_change{settings_.star.scale != star.scale ||
                             settings_.star.size_multiplier != star.size_multiplier ||
                             settings_.bright_star.size_multiplier != bright_star.size_multiplier};
    auto const shader_parameter_change{
        settings_.star != star || settings_.bright_star != bright_star ||
        settings_.twinkle != twinkle || settings_.galactic_haze != galactic_haze ||
        colours_.galactic_haze != colours.galactic_haze ||
        settings_.galactic_core != galactic_core ||
        colours_.galactic_core != colours.galactic_core || settings_.nebular_knot != nebular_knot ||
        colours_.nebular_knot != colours.nebular_knot};

    settings_ = settings;
    colours_ = colours;
    has_settings_ = true;
    if (structural_change) {
        UpdateBounds();
        MarkRenderStateDirty();
    } else if (shader_parameter_change) {
        if (bounds_change) {
            UpdateBounds();
            MarkRenderTransformDirty();
        }
        MarkRenderDynamicDataDirty();
    }
}

FPrimitiveSceneProxy* UGpuStarfieldComponent::CreateSceneProxy() {
    if (!IsValid(material_) || !has_settings_) {
        if (!IsValid(material_)) {
            UE_LOG(LogGpuStarfield, Warning, TEXT("GPU starfield material is unavailable."));
        }
        return nullptr;
    }

    return new FGpuStarfieldSceneProxy{
        this, material_, make_render_parameters(settings_, colours_)};
}

FBoxSphereBounds UGpuStarfieldComponent::CalcBounds(FTransform const& local_to_world) const {
    auto const& star{settings_.star};
    auto const radius{base_starfield_radius * star.scale +
                      base_star_size * star.scale * star.size_multiplier *
                          settings_.bright_star.size_multiplier};
    return FBoxSphereBounds{FVector::ZeroVector, FVector{radius}, radius}.TransformBy(
        local_to_world);
}

void UGpuStarfieldComponent::SendRenderDynamicData_Concurrent() {
    Super::SendRenderDynamicData_Concurrent();

    if (SceneProxy == nullptr) {
        return;
    }

    auto* const scene_proxy{static_cast<FGpuStarfieldSceneProxy*>(SceneProxy)};
    auto const parameters{make_render_parameters(settings_, colours_)};
    ENQUEUE_RENDER_COMMAND(UpdateGpuStarfieldParameters)
    ([scene_proxy, parameters](FRHICommandListImmediate& rhi_command_list) {
        scene_proxy->set_parameters_render_thread(parameters);
    });
}

void UGpuStarfieldComponent::GetUsedMaterials(TArray<UMaterialInterface*>& out_materials,
                                              bool const get_debug_materials) const {
    if (IsValid(material_)) {
        out_materials.AddUnique(material_);
    }
}

} // namespace ioj
