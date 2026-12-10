#pragma once
#include <ioj/presentation/gpu_spark_burst.h>

#include "RenderGraphResources.h"

#include <memory_resource>
#include <vector>

class FSparkParticleBuffer final {
  public:
    void initialise(FRHICommandListImmediate& command_list, int32 capacity);
    void expand(FRHICommandListImmediate& rhi_command_list,
                std::pmr::vector<ioj::presentation::GpuSparkBurst>&& bursts,
                std::pmr::vector<uint32>&& selection_indices);
    void clear(FRHICommandListImmediate& rhi_command_list);

    auto srv() const -> FShaderResourceViewRHIRef;
  private:
    TRefCountPtr<FRDGPooledBuffer> pooled_buffer_;
};
