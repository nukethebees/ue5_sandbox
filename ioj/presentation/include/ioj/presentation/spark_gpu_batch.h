#pragma once

#include <ioj/presentation/gpu_spark_burst.h>
#include <ioj/virtual_array.h>

#include <cstddef>
#include <cstdint>

namespace ioj::presentation {
struct SparkGpuBatch {
    void clear();
    auto upload_bytes() const -> std::size_t;

    VirtualArray<GpuSparkBurst> bursts;
    VirtualArray<std::uint32_t> selection_indices;
};
}
