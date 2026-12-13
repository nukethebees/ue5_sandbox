#include <ioj/presentation/sparks.h>

#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/presentation/spark_queue.h>
#include <ioj/presentation/spark_storage.h>
#include <ioj/settings/spark_settings.h>
#include <ioj/srgb_colour.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <memory_resource>
#include <numbers>
#include <vector>

namespace ioj::presentation {
auto normalize_spark_renderer_settings(SparkRendererSettings settings) -> SparkRendererSettings {
    SparkRendererSettings const defaults;
    settings.capacity = std::clamp(settings.capacity, 1, 1000000);
    settings.maximum_draw_distance = std::isfinite(settings.maximum_draw_distance)
                                       ? std::max(0.f, settings.maximum_draw_distance)
                                       : defaults.maximum_draw_distance;
    settings.acceleration =
        is_finite(settings.acceleration) ? settings.acceleration : defaults.acceleration;
    settings.minimum_thickness_pixels = std::isfinite(settings.minimum_thickness_pixels)
                                          ? std::max(0.f, settings.minimum_thickness_pixels)
                                          : defaults.minimum_thickness_pixels;
    settings.maximum_thickness_pixels = std::isfinite(settings.maximum_thickness_pixels)
                                          ? settings.maximum_thickness_pixels
                                          : defaults.maximum_thickness_pixels;
    settings.maximum_thickness_pixels =
        std::max(settings.minimum_thickness_pixels, settings.maximum_thickness_pixels);
    settings.maximum_length_pixels = std::isfinite(settings.maximum_length_pixels)
                                       ? std::max(0.f, settings.maximum_length_pixels)
                                       : defaults.maximum_length_pixels;
    return settings;
}
namespace spark_detail {
auto linear_colour(SrgbColour const colour) -> Vector3f {
    auto const channel = [](std::uint8_t const value) {
        auto const encoded{static_cast<double>(value) / 255.0};
        return static_cast<float>(encoded <= 0.04045 ? encoded / 12.92
                                                     : std::pow((encoded + 0.055) / 1.055, 2.4));
    };
    return {channel(colour.r), channel(colour.g), channel(colour.b)};
}

auto impact_seed(sim::SimTick const tick, Vector3f const location, std::uint32_t const ordinal)
    -> std::uint32_t {
    // Preserve the previous seed over the three little-endian float components.
    constexpr auto crc_table = [] {
        std::array<std::uint32_t, 256> table{};
        for (std::uint32_t byte{}; byte < table.size(); ++byte) {
            auto crc{byte << 24};
            for (int bit{}; bit < 8; ++bit) {
                crc = (crc << 1) ^ ((crc & 0x80000000u) != 0 ? 0x04c11db7u : 0u);
            }
            table[byte] = crc;
        }
        return table;
    }();
    auto crc{0xffffffffu};
    for (auto const component : std::array{location.x(), location.y(), location.z()}) {
        auto bits{std::bit_cast<std::uint32_t>(component)};
        for (int byte{}; byte < 4; ++byte) {
            crc = (crc << 8) ^ crc_table[(crc >> 24) ^ (bits & 0xffu)];
            bits >>= 8;
        }
    }

    auto const combine = [](std::uint32_t const a, std::uint32_t const b) {
        return a ^ (b + 0x9e3779b9u + (a << 6) + (a >> 2));
    };
    auto const tick_hash{combine(static_cast<std::uint32_t>(tick.value()),
                                 static_cast<std::uint32_t>(tick.value() >> 32))};
    return combine(combine(tick_hash, ~crc), ordinal);
}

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
    std::pmr::vector<std::int32_t> counts;
    std::int64_t requested{};
    std::int32_t admitted{};
};
auto select(std::span<SparkBurst const> const bursts,
            std::int32_t const capacity,
            std::pmr::memory_resource& memory) -> Selection {
    Selection result{.counts = std::pmr::vector<std::int32_t>{&memory}};
    result.counts.reserve(bursts.size());
    for (auto const& burst : bursts) {
        auto const count{spark_particle_count(burst)};
        result.counts.push_back(count);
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

auto spark_particle_count(SparkBurst const& burst) -> std::int32_t {
    auto const& emission{burst.emission};
    auto const& style{burst.style};
    auto const valid{style.count > 0 && is_finite(emission.location) &&
                     is_finite(emission.direction) && is_finite(emission.colour) &&
                     std::isfinite(style.intensity) && style.intensity > 0.f &&
                     std::isfinite(style.spread_angle_degrees) &&
                     std::isfinite(style.streak_time) && style.lifetime.max() > 0.f};
    return valid ? style.count : 0;
}
void SparkGpuBatch::clear() {
    bursts.clear();
    selection_indices.clear();
}
auto SparkGpuBatch::upload_bytes() const -> std::size_t {
    return bursts.size() * sizeof(GpuSparkBurst) + selection_indices.size() * sizeof(std::uint32_t);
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
    auto const selection{
        spark_detail::select(bursts, capacity(), *pending.bursts.get_allocator().resource())};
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
        auto const burst_count{bursts.size()};
        for (std::size_t index{}; index < burst_count; ++index) {
            auto const particle_count{selection.counts[index]};
            if (particle_count == 0) {
                continue;
            }
            append(index, particle_count, GpuSparkBurst::direct_particle_indices);
            cursor_ = (cursor_ + particle_count) % capacity();
        }
    } else {
        std::size_t burst_index{};
        std::int64_t burst_start{};
        bool has_burst{};
        for (std::int32_t index{}; index < count; ++index) {
            auto const flattened{spark_detail::flattened_index(selection, index)};
            auto const previous{burst_index};
            while (burst_index + 1 < bursts.size() &&
                   flattened >= burst_start + selection.counts[burst_index]) {
                burst_start += selection.counts[burst_index++];
            }
            if (!has_burst || previous != burst_index) {
                append(
                    burst_index, 0, static_cast<std::uint32_t>(pending.selection_indices.size()));
                has_burst = true;
            }
            pending.selection_indices.push_back(
                static_cast<std::uint32_t>(flattened - burst_start));
            ++pending.bursts.back().allocation.z();
            cursor_ = (cursor_ + 1) % capacity();
        }
    }
    return {selection.requested, count, replaced};
}
SparkQueue::SparkQueue(std::int32_t const capacity,
                       float const effect_time,
                       std::pmr::memory_resource& memory)
    : bursts_{&memory}
    , capacity_{capacity}
    , effect_time_{effect_time} {
    assert(capacity >= 0);
}
void SparkQueue::set_capacity(std::int32_t const capacity) {
    assert(capacity >= 0);
    assert(bursts_.empty());
    capacity_ = capacity;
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

void LevelPresentationSystems::initialize_sparks(settings::Presentation const& styles) {
    sparks_.set_capacity(normalize_spark_renderer_settings(styles.gpu_sparks).capacity);
    spark_style_ = styles.laser_projectiles.impact_sparks;
    auto const& palette{styles.team_colours};
    spark_colours_[Team::White] = spark_detail::linear_colour(palette.white);
    spark_colours_[Team::Red] = spark_detail::linear_colour(palette.red);
    spark_colours_[Team::Green] = spark_detail::linear_colour(palette.green);
    spark_colours_[Team::Blue] = spark_detail::linear_colour(palette.blue);
    spark_colours_[Team::Magenta] = spark_detail::linear_colour(palette.magenta);
    spark_colours_[Team::Yellow] = spark_detail::linear_colour(palette.yellow);
}

auto LevelPresentationSystems::update_sparks(float const seconds, FrameEvents const& events)
    -> SparkFrameView {
    sparks_.clear_pending();
    sparks_.advance(seconds);
    if (spark_style_.count > 0) {
        auto const impacts{events.impacts};
        auto tick{events.base_tick};
        std::uint32_t first{};
        for (auto const counts : events.ticks) {
            for (auto index{first}; index < counts.impacts; ++index) {
                auto const location{impacts.locations[index]};
                auto const source{impacts.sources[index]};
                Vector3f colour{1.f, 1.f, 1.f};
                switch (source.type) {
                    case sim::EntityType::PlayerShip:
                    case sim::EntityType::Fighter:
                    case sim::EntityType::Turret:
                        colour = spark_colours_[source.team];
                        break;
                    default:
                        break;
                }
                sparks_.queue(
                    {.emission = {.location = location,
                                  .direction = impacts.emission_directions[index],
                                  .colour = colour,
                                  .seed = spark_detail::impact_seed(tick, location, index - first)},
                     .style = spark_style_});
            }
            first = counts.impacts;
            tick.set_value(tick.value() + 1);
        }
    }
    return {sparks_.bursts(), sparks_.effect_time(), sparks_.dropped_bursts()};
}
}
