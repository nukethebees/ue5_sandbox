#pragma once

#include <ioj/gfx/explosion_configuration.h>
#include <ioj/gfx/explosion_frame_view.h>
#include <ioj/gfx/explosion_spawn.h>
#include <ioj/gfx/explosion_spawn_range.h>
#include <ioj/gfx/explosion_style_index.h>
#include <ioj/settings/explosion_effect.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ioj {
struct ExplosionShowcase {
    static constexpr std::size_t count{5};
    static constexpr float repeat_seconds{3.8f};

    void configure(std::size_t index,
                   Vector3f centre,
                   settings::ExplosionEffect effect,
                   float delay) {
        due[index] = delay;
        placements[index] = {centre, {}};
        if (is_explosion_enabled(effect)) {
            configurations[configuration_count] = pack_explosion_configuration(effect);
            placements[index].configuration = ExplosionStyleIndex{configuration_count++};
        }
    }

    auto configuration_view() const -> std::span<ExplosionConfiguration const> {
        return {configurations.data(), configuration_count};
    }

    auto advance(float seconds) -> ExplosionFrameView {
        clock += seconds;
        std::size_t ready_count{};
        for (std::size_t index{}; index < count; ++index) {
            if (!placements[index].configuration.is_valid() || due[index] > clock) {
                continue;
            }

            ready[ready_count++] = placements[index];
            do {
                due[index] += repeat_seconds;
            } while (due[index] <= clock);
        }

        range = {ready_count, clock};
        return {clock, {ready.data(), ready_count}, {&range, ready_count != 0 ? 1u : 0u}};
    }

    std::array<ExplosionSpawn, count> placements{};
    std::array<ExplosionSpawn, count> ready{};
    std::array<ExplosionConfiguration, count> configurations{};
    std::array<float, count> due{};
    ExplosionSpawnRange range{};
    float clock{};
    std::uint32_t configuration_count{};
};
}
