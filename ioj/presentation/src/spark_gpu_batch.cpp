#include <ioj/presentation/spark_gpu_batch.h>

#include <ioj/presentation/gpu_spark_burst.h>

#include <cstddef>
#include <cstdint>

namespace ioj::presentation {
void SparkGpuBatch::clear() {
    bursts.clear();
    selection_indices.clear();
}
auto SparkGpuBatch::upload_bytes() const -> std::size_t {
    return bursts.size() * sizeof(GpuSparkBurst) + selection_indices.size() * sizeof(std::uint32_t);
}
}
