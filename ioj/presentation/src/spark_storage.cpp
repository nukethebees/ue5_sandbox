#include <ioj/presentation/spark_storage.h>

#include <ioj/frame_array.h>
#include <ioj/presentation/gpu_spark_burst.h>
#include <ioj/presentation/sparks.h>
#include <ioj/require.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <utility>

namespace ioj::presentation {
namespace spark_detail {
auto cone_cosine(float const spread_angle_degrees) -> float {
    return std::cos(std::clamp(spread_angle_degrees, 0.f, 180.f) *
                    (std::numbers::pi_v<float> / 180.f));
}
auto direction(SparkBurst const& burst) -> Vector3f {
    auto const value{burst.emission.direction};
    return size_squared(value) < 1.e-8f ? Vector3f{0.f, 0.f, 1.f} : safe_normal(value);
}
auto gpu_burst(SparkBurst const& burst,
               float const time,
               std::int32_t const first,
               std::int32_t const count,
               std::uint32_t const selection) -> GpuSparkBurst {
    auto const& emission{burst.emission};
    auto const& style{burst.style};
    auto const axis{direction(burst)};
    return {{emission.location.x(), emission.location.y(), emission.location.z(), time},
            {axis.x(), axis.y(), axis.z(), cone_cosine(style.spread_angle_degrees)},
            {emission.colour.x(), emission.colour.y(), emission.colour.z(), style.intensity},
            {style.speed.min(), style.speed.max(), style.lifetime.min(), style.lifetime.max()},
            {style.size.min(), style.size.max(), style.streak_time, 0.f},
            {emission.seed,
             static_cast<std::uint32_t>(first),
             static_cast<std::uint32_t>(count),
             selection}};
}
struct Selection {
    std::int64_t requested{};
    std::int32_t admitted{};
};
auto select(std::span<SparkBurst const> const bursts,
            std::int32_t const capacity,
            std::span<std::int32_t> counts) -> Selection {
    Selection result;
    auto const size{bursts.size()};
    for (std::size_t index{}; index < size; ++index) {
        auto const count{spark_particle_count(bursts[index])};
        counts[index] = count;
        result.requested += count;
    }
    result.admitted =
        static_cast<std::int32_t>(std::min<std::int64_t>(result.requested, std::max(0, capacity)));
    return result;
}
auto flattened_index(Selection const& selection, std::int32_t const admitted_index)
    -> std::int64_t {
    auto const quotient{selection.requested / selection.admitted};
    auto const remainder{selection.requested % selection.admitted};
    auto const numerator{(quotient % 2) * selection.admitted +
                         (static_cast<std::int64_t>(admitted_index) * 2 + 1) * remainder};
    return static_cast<std::int64_t>(admitted_index) * quotient + quotient / 2 +
           numerator / (static_cast<std::int64_t>(selection.admitted) * 2);
}
}

void SparkStorage::reset(std::int32_t const capacity) {
    assert(capacity >= 0);
    capacity_ = capacity;
    clear();
}
void SparkStorage::clear() {
    cursor_ = 0;
    allocated_slots_ = 0;
    latest_expiry_time_ = 0.f;
}
auto SparkStorage::capacity() const -> std::int32_t {
    return capacity_;
}
auto SparkStorage::latest_expiry_time() const -> float {
    return latest_expiry_time_;
}
auto SparkStorage::append_bursts(std::span<SparkBurst const> const bursts,
                                 float const effect_time,
                                 SparkGpuBatch& pending) -> SparkSubmissionResult {
    require(std::in_range<std::uint32_t>(bursts.size()), "Too many spark bursts");
    FrameArray<std::int32_t> counts;
    counts.resize_uninitialised(static_cast<std::uint32_t>(bursts.size()));
    auto const selection{spark_detail::select(bursts, capacity(), counts.view())};
    auto const count{selection.admitted};
    if (count == 0) {
        return {.requested = selection.requested};
    }
    auto const replaced{std::max(count - (capacity() - allocated_slots_), 0)};
    allocated_slots_ = std::min(capacity(), allocated_slots_ + count);
    auto append = [&](std::size_t const index,
                      std::int32_t const particle_count,
                      std::uint32_t const selection_first) {
        pending.bursts.push_back(spark_detail::gpu_burst(
            bursts[index], effect_time, cursor_, particle_count, selection_first));
        latest_expiry_time_ =
            std::max(latest_expiry_time_, effect_time + bursts[index].style.lifetime.max());
    };
    if (selection.requested <= capacity()) {
        auto const burst_count{counts.size()};
        for (std::uint32_t index{}; index < burst_count; ++index) {
            auto const particle_count{counts[index]};
            if (particle_count == 0) {
                continue;
            }
            append(index, particle_count, GpuSparkBurst::direct_particle_indices);
            cursor_ = (cursor_ + particle_count) % capacity();
        }
    } else {
        std::uint32_t burst_index{};
        std::int64_t burst_start{};
        bool has_burst{};
        for (std::int32_t index{}; index < count; ++index) {
            auto const flattened{spark_detail::flattened_index(selection, index)};
            auto const previous{burst_index};
            while (burst_index + 1 < bursts.size() &&
                   flattened >= burst_start + counts[burst_index]) {
                burst_start += counts[burst_index++];
            }
            if (!has_burst || previous != burst_index) {
                append(
                    burst_index, 0, static_cast<std::uint32_t>(pending.selection_indices.size()));
                has_burst = true;
            }
            pending.selection_indices.push_back(
                static_cast<std::uint32_t>(flattened - burst_start));
            ++pending.bursts[pending.bursts.size() - 1].allocation.z();
            cursor_ = (cursor_ + 1) % capacity();
        }
    }
    return {selection.requested, count, replaced};
}
}
