#include <ioj/presentation/entity_overlay.h>

#include <ioj/presentation/color4f.h>
#include <ioj/presentation/entity_overlay_health_maximums.h>
#include <ioj/presentation/entity_overlay_team_colours.h>
#include <ioj/virtual_array.h>

#include <algorithm>
#include <cmath>

namespace ioj::presentation {
auto sanitize_entity_overlay_settings(settings::EntityOverlay settings) -> settings::EntityOverlay {
    settings.minimum_bar_scale = std::max(settings.minimum_bar_scale, 0.01f);
    settings.maximum_bar_scale = std::max(settings.maximum_bar_scale, settings.minimum_bar_scale);
    return settings;
}

namespace entity_overlay_detail {
auto pack_display_data(Color4f const colour) -> std::uint32_t {
    constexpr std::uint32_t has_fill_color{1U << 2U};
    auto const channel = [](float value) {
        return static_cast<std::uint32_t>(std::lround(std::clamp(value, 0.f, 1.f) * 255.f));
    };
    return has_fill_color | (channel(colour.r) << 8U) | (channel(colour.g) << 16U) |
           (channel(colour.b) << 24U);
}

auto inverse_maximum_health(EntityType const type, EntityOverlayHealthMaximums const maximums)
    -> float {
    std::int32_t maximum{};
    switch (type) {
        case EntityType::CapitalShip: {
            maximum = maximums.capital_ship;
            break;
        }
        case EntityType::Fighter: {
            maximum = maximums.fighter;
            break;
        }
        case EntityType::Turret: {
            maximum = maximums.turret;
            break;
        }
        default: {
            return 0.0f;
        }
    }
    return maximum > 0 ? 1.0f / static_cast<float>(maximum) : 0.0f;
}

auto team_colour(EntityType const type, Team const team, EntityOverlayTeamColours const& colours)
    -> Color4f {
    switch (type) {
        case EntityType::CapitalShip: {
            return colours.capital_ship[team];
        }
        case EntityType::Fighter: {
            return colours.fighter[team];
        }
        case EntityType::Turret: {
            return colours.turret[team];
        }
        default: {
            return {1.f, 1.f, 1.f, 1.f};
        }
    }
}
}

auto collect_entity_overlay_instances(std::span<AgentDisplayBatch const> const batches,
                                      sim::EntityTypeRadii const& entity_type_radii,
                                      EntityOverlayTeamColours const& team_colours,
                                      EntityOverlayHealthMaximums const& maximum_health,
                                      Vector3f const origin,
                                      float const maximum_range,
                                      VirtualArray<EntityOverlayInstance>& output_instances)
    -> EntityOverlayCollectionResult {
    auto const count{display_entity_count(batches)};
    output_instances.clear();
    output_instances.reserve(count);
    auto const range{std::max(maximum_range, 0.f)};
    auto const range_squared{range * range};

    for (auto const& batch : batches) {
        auto const batch_count{batch.num()};
        auto const entity_type{batch.type};
        auto const inverse_health{
            entity_overlay_detail::inverse_maximum_health(entity_type, maximum_health)};
        if (inverse_health <= 0.0f) {
            continue;
        }

        auto const radius{entity_type_radii[entity_type]};
        auto const world_radius{std::isfinite(radius) ? std::max(radius, 0.f) : 0.f};
        for (std::uint32_t index{}; index < batch_count; ++index) {
            auto const health{batch.health(index)};
            if (health.is_dead()) {
                continue;
            }

            auto const position{batch.locations[index]};
            auto const dx{position.x() - origin.x()};
            auto const dy{position.y() - origin.y()};
            auto const dz{position.z() - origin.z()};
            if (dx * dx + dy * dy + dz * dz > range_squared) {
                continue;
            }

            auto const display_data{entity_overlay_detail::pack_display_data(
                entity_overlay_detail::team_colour(entity_type, batch.team(index), team_colours))};
            auto const normalized_health{static_cast<float>(health.value()) * inverse_health};
            output_instances.push_back(
                EntityOverlayInstance{.world_position = position,
                                      .health = std::clamp(normalized_health, 0.f, 1.f),
                                      .world_radius = world_radius,
                                      .display_data = display_data});
        }
    }
    return {.candidate_count = static_cast<std::int32_t>(output_instances.size())};
}
}
