#include <ioj/presentation/spark_queue.h>

#include <ioj/presentation/sparks.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>

namespace ioj::presentation {
SparkQueue::SparkQueue(std::int32_t const capacity,
                       float const effect_time,
                       std::pmr::memory_resource& memory)
    : bursts_{&memory}
    , capacity_{capacity}
    , effect_time_{effect_time} {
    assert(capacity >= 0);
}
void SparkQueue::queue(SparkBurst const& burst) {
    if (spark_particle_count(burst) == 0) {
        return;
    }
    if (bursts_.size() >= static_cast<std::size_t>(capacity_)) {
        ++dropped_bursts_;
        return;
    }
    bursts_.push_back(burst);
}
void SparkQueue::set_capacity(std::int32_t const capacity) {
    assert(capacity >= 0);
    assert(bursts_.empty());
    capacity_ = capacity;
}
void SparkQueue::advance(float const delta_seconds) {
    if (std::isfinite(delta_seconds)) {
        effect_time_ += std::max(0.f, delta_seconds);
    }
}
void SparkQueue::clear_pending() {
    bursts_.clear();
}
auto SparkQueue::bursts() const -> std::span<SparkBurst const> {
    return bursts_;
}
auto SparkQueue::effect_time() const -> float {
    return effect_time_;
}
auto SparkQueue::dropped_bursts() const -> std::int64_t {
    return dropped_bursts_;
}
}
