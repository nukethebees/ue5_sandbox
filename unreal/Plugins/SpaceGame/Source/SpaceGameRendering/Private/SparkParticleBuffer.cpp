#include "SparkParticleBuffer.h"

#include "GlobalShader.h"
#include "ProfilingDebugging/CountersTrace.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "ShaderParameterStruct.h"
#include "Templates/RefCounting.h"

TRACE_DECLARE_INT_COUNTER(SandboxSparkBurstUploadBytes, TEXT("Sandbox/Sparks/BurstUploadBytes"));

namespace SpaceGame::Sparks::ParticleBufferPrivate {
inline constexpr uint32 maximum_dispatch_groups_x{65535};

class FSparkExpansionCS final : public FGlobalShader {
  public:
    DECLARE_GLOBAL_SHADER(FSparkExpansionCS);
    SHADER_USE_PARAMETER_STRUCT(FSparkExpansionCS, FGlobalShader);

    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
    SHADER_PARAMETER(uint32, SparkBurstCount)
    SHADER_PARAMETER(uint32, SparkBurstGroupsX)
    SHADER_PARAMETER(uint32, SparkParticleCapacity)
    SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FGpuSparkBurst>, SparkBursts)
    SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, SparkSelectionIndices)
    SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<FSparkParticleRecord>, SparkParticles)
    END_SHADER_PARAMETER_STRUCT()

    static auto ShouldCompilePermutation(FGlobalShaderPermutationParameters const& parameters)
        -> bool {
        return IsFeatureLevelSupported(parameters.Platform, ERHIFeatureLevel::SM5);
    }
};

IMPLEMENT_GLOBAL_SHADER(FSparkExpansionCS,
                        "/Plugin/SpaceGame/Private/Sparks/SparkExpansion.usf",
                        "expand_spark_bursts_cs",
                        SF_Compute);
} // namespace SpaceGame::Sparks::ParticleBufferPrivate

void FSparkParticleBuffer::initialise(FRHICommandListImmediate& command_list,
                                      int32 const capacity) {
    FRDGBuilder graph{command_list};
    // FSparkParticleRecord in the expansion and vertex shaders contains four float4s.
    auto const descriptor{FRDGBufferDesc::CreateStructuredDesc(4 * sizeof(FVector4f), capacity)};
    auto const buffer{graph.CreateBuffer(descriptor, TEXT("Sparks.ParticleData"))};
    AddClearUAVPass(graph, graph.CreateUAV(buffer), 0);
    graph.QueueBufferExtraction(buffer, &pooled_buffer_, ERHIAccess::SRVMask);
    graph.Execute();
}

void FSparkParticleBuffer::expand(FRHICommandListImmediate& rhi_command_list,
                                  std::pmr::vector<ioj::presentation::GpuSparkBurst>&& bursts,
                                  std::pmr::vector<uint32>&& selection_indices) {
    if (!pooled_buffer_.IsValid() || bursts.empty()) {
        return;
    }

    auto const burst_count{static_cast<uint32>(bursts.size())};
    auto const particle_capacity{pooled_buffer_->Desc.NumElements};
    auto const upload_bytes{bursts.size() * sizeof(ioj::presentation::GpuSparkBurst) +
                            selection_indices.size() * sizeof(uint32)};
    if (selection_indices.empty()) {
        selection_indices.push_back(0);
    }

    FRDGBuilder graph_builder{rhi_command_list};
    auto const particle_buffer{graph_builder.RegisterExternalBuffer(pooled_buffer_)};
    auto const& upload_bursts{
        *graph_builder.AllocObject<std::pmr::vector<ioj::presentation::GpuSparkBurst>>(
            std::move(bursts))};
    auto const& upload_indices{
        *graph_builder.AllocObject<std::pmr::vector<uint32>>(std::move(selection_indices))};
    auto const burst_buffer{
        CreateStructuredBuffer(graph_builder,
                               TEXT("Sparks.Bursts"),
                               sizeof(ioj::presentation::GpuSparkBurst),
                               static_cast<uint32>(upload_bursts.size()),
                               upload_bursts.data(),
                               upload_bursts.size() * sizeof(ioj::presentation::GpuSparkBurst),
                               ERDGInitialDataFlags::NoCopy)};
    auto const selection_buffer{CreateStructuredBuffer(graph_builder,
                                                       TEXT("Sparks.SelectionIndices"),
                                                       sizeof(uint32),
                                                       static_cast<uint32>(upload_indices.size()),
                                                       upload_indices.data(),
                                                       upload_indices.size() * sizeof(uint32),
                                                       ERDGInitialDataFlags::NoCopy)};
    auto* const parameters{graph_builder.AllocParameters<
        SpaceGame::Sparks::ParticleBufferPrivate::FSparkExpansionCS::FParameters>()};
    auto const groups_x{FMath::Min(
        burst_count, SpaceGame::Sparks::ParticleBufferPrivate::maximum_dispatch_groups_x)};
    auto const groups_y{FMath::DivideAndRoundUp(burst_count, groups_x)};
    parameters->SparkBurstCount = burst_count;
    parameters->SparkBurstGroupsX = groups_x;
    parameters->SparkParticleCapacity = particle_capacity;
    parameters->SparkBursts = graph_builder.CreateSRV(burst_buffer);
    parameters->SparkSelectionIndices = graph_builder.CreateSRV(selection_buffer);
    parameters->SparkParticles = graph_builder.CreateUAV(particle_buffer);

    auto const shader{TShaderMapRef<SpaceGame::Sparks::ParticleBufferPrivate::FSparkExpansionCS>{
        GetGlobalShaderMap(GMaxRHIFeatureLevel)}};
    FComputeShaderUtils::AddPass(
        graph_builder,
        RDG_EVENT_NAME("Sparks.Expand %u bursts", burst_count),
        shader,
        parameters,
        FIntVector{static_cast<int32>(groups_x), static_cast<int32>(groups_y), 1});
    graph_builder.SetBufferAccessFinal(particle_buffer, ERHIAccess::SRVMask);
    graph_builder.Execute();
    TRACE_COUNTER_SET_ALWAYS(SandboxSparkBurstUploadBytes, upload_bytes);
}

void FSparkParticleBuffer::clear(FRHICommandListImmediate& rhi_command_list) {
    if (!pooled_buffer_.IsValid()) {
        return;
    }

    FRDGBuilder graph_builder{rhi_command_list};
    auto const particle_buffer{graph_builder.RegisterExternalBuffer(pooled_buffer_)};
    AddClearUAVPass(graph_builder, graph_builder.CreateUAV(particle_buffer), 0);
    graph_builder.SetBufferAccessFinal(particle_buffer, ERHIAccess::SRVMask);
    graph_builder.Execute();
}

auto FSparkParticleBuffer::srv() const -> FShaderResourceViewRHIRef {
    return pooled_buffer_.IsValid() ? pooled_buffer_->GetSRV() : nullptr;
}
