#include <ioj/presentation/spark_queue.h>
#include <ioj/presentation/spark_storage.h>
#include <ioj/presentation/sparks.h>
#include <ioj/settings/spark_settings.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace spark_tests {
using namespace ioj;
using namespace ioj::presentation;

auto make_burst() -> SparkBurst {
    return {.emission = {.location = {10.f, 20.f, 30.f},
                         .direction = {1.f, 0.f, 0.f},
                         .colour = {1.f, 0.5f, 0.25f},
                         .seed = 12345},
            .style = {.count = 32,
                      .speed = {100.f, 200.f},
                      .lifetime = {1.f, 2.f},
                      .size = {3.f, 5.f},
                      .intensity = 10.f,
                      .spread_angle_degrees = 45.f,
                      .streak_time = 0.1f}};
}
TEST(IojSparks, InvalidAndZeroCountBurstsAreIgnored) {
    auto zero{make_burst()};
    zero.style.count = 0;
    auto invalid{make_burst()};
    invalid.emission.location.x() = std::numeric_limits<float>::quiet_NaN();
    auto reversed{make_burst()};
    reversed.style.count = 2;
    reversed.style.lifetime = {2.f, 1.f};
    std::array const bursts{zero, invalid, reversed};
    SparkStorage storage;
    SparkGpuBatch pending;
    storage.reset(10);
    auto const result{storage.append_bursts(bursts, 0.f, pending)};
    EXPECT_EQ(result.requested, 2);
    EXPECT_EQ(result.admitted, 2);
    EXPECT_EQ(pending.bursts.size(), 1u);
}
TEST(IojSparks, GpuPlansContainSelectionIndicesAndBoundedAllocations) {
    SparkStorage storage;
    storage.reset(10);
    auto first{make_burst()};
    first.style.count = 100;
    auto second{first};
    ++second.emission.seed;
    std::array const bursts{first, second};
    SparkGpuBatch pending;
    auto const result{storage.append_bursts(bursts, 0.f, pending)};
    EXPECT_EQ(result.requested, 200);
    EXPECT_EQ(result.admitted, 10);
    EXPECT_EQ(result.replaced_slots, 0);
    ASSERT_EQ(pending.bursts.size(), 2u);
    EXPECT_EQ(pending.bursts[0].allocation, (Vector<std::uint32_t, 4>{12345, 0, 5, 0}));
    EXPECT_EQ(pending.bursts[1].allocation, (Vector<std::uint32_t, 4>{12346, 5, 5, 5}));
    EXPECT_TRUE(
        std::ranges::equal(pending.selection_indices,
                           (std::vector<std::uint32_t>{10, 30, 50, 70, 90, 10, 30, 50, 70, 90})));
    EXPECT_EQ(pending.upload_bytes(), 232u);
    EXPECT_EQ(storage.append_bursts(bursts, 0.f, pending).replaced_slots, 10);
    EXPECT_EQ(pending.bursts[2].allocation.w(), 10u);
    storage.clear();
    pending.clear();
    EXPECT_EQ(storage.append_bursts(bursts, 0.f, pending).replaced_slots, 0);
}
TEST(IojSparks, BoundedQueueAdvancesTimeAndDrainsPendingBursts) {
    SparkQueue queue{2};
    auto burst{make_burst()};
    queue.queue(burst);
    ++burst.emission.seed;
    queue.queue(burst);
    queue.queue(burst);
    ASSERT_EQ(queue.bursts().size(), 2u);
    EXPECT_EQ(queue.bursts()[0].emission.seed, 12345u);
    EXPECT_EQ(queue.bursts()[1].emission.seed, 12346u);
    EXPECT_EQ(queue.dropped_bursts(), 1);
    queue.advance(2.f);
    queue.advance(-1.f);
    queue.advance(std::numeric_limits<float>::quiet_NaN());
    EXPECT_EQ(queue.effect_time(), 2.f);
    queue.clear_pending();
    EXPECT_TRUE(queue.bursts().empty());
    EXPECT_EQ(queue.effect_time(), 2.f);
}

TEST(IojSparks, RendererSettingsClampLimitsAndRejectNonfiniteValues) {
    SparkRendererSettings settings{
        .capacity = -1,
        .maximum_draw_distance = -1.f,
        .acceleration = {std::numeric_limits<float>::quiet_NaN(), 0.f, 0.f},
        .minimum_thickness_pixels = 8.f,
        .maximum_thickness_pixels = 2.f,
        .maximum_length_pixels = std::numeric_limits<float>::infinity()};
    auto const normalized{normalize_spark_renderer_settings(settings)};
    EXPECT_EQ(normalized.capacity, 1);
    EXPECT_EQ(normalized.maximum_draw_distance, 0.f);
    EXPECT_TRUE(is_finite(normalized.acceleration));
    EXPECT_EQ(normalized.minimum_thickness_pixels, 8.f);
    EXPECT_EQ(normalized.maximum_thickness_pixels, 8.f);
    EXPECT_TRUE(std::isfinite(normalized.maximum_length_pixels));
}
}
