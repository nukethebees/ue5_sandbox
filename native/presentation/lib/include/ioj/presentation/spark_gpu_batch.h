#pragma once

#include <ioj/presentation/gpu_spark_burst.h>

#include <cstddef>
#include <memory_resource>
#include <vector>

namespace ioj::presentation {
struct SparkGpuBatch {
    explicit SparkGpuBatch(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : bursts{&memory}
        , selection_indices{&memory} {}

    void clear();
    auto upload_bytes() const -> std::size_t;

    std::pmr::vector<GpuSparkBurst> bursts;
    std::pmr::vector<std::uint32_t> selection_indices;
};
}
