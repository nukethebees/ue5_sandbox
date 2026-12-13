#pragma once

#include <ioj/presentation/spark_burst.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::presentation {
class SparkQueue {
  public:
    explicit SparkQueue(std::int32_t capacity,
                        float effect_time = 0.f,
                        std::pmr::memory_resource& memory = *std::pmr::get_default_resource());
    void queue(SparkBurst const& burst);
    void set_capacity(std::int32_t capacity);
    void advance(float delta_seconds);
    void clear_pending();
    auto bursts() const -> std::span<SparkBurst const>;
    auto effect_time() const -> float;
    auto dropped_bursts() const -> std::int64_t;
  private:
    std::pmr::vector<SparkBurst> bursts_;
    std::int32_t capacity_{};
    float effect_time_{};
    std::int64_t dropped_bursts_{};
};
}
