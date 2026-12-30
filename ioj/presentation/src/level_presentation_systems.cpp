#include <ioj/presentation/level_presentation_systems.h>

#include <ioj/frame_array.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/levels/presentation_mode.h>
#include <ioj/levels/team.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/level_init.h>
#include <ioj/presentation/observer_camera.h>
#include <ioj/presentation/sparks.h>
#include <ioj/require.h>
#include <ioj/rotator3d.h>
#include <ioj/settings/presentation.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/levels/hud_settings.h>
#include <ioj/sim/sim_tick.h>
#include <ioj/srgb_colour.h>

#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <utility>

namespace ioj::presentation {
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
}

void LevelPresentationSystems::initialize(levels::LevelDefinition const& definition,
                                          levels::LaunchOptions const& options,
                                          sim::SimClock const& clock,
                                          float const observer_speed,
                                          LevelInit& init,
                                          LevelFrame& frame) {
    if (options.presentation_mode == levels::PresentationMode::SimulationOnly) {
        return;
    }

    mode_ = Mode::Visual;
    auto const& settings{definition.settings()};
    explosions_.initialize(settings.presentation, clock);
    init.explosion_configurations = explosions_.configurations();
    initialize_sparks(settings.presentation);
    initialize_hud(settings.hud, frame);

    if (options.observer_camera || definition.camera()) {
        initialize_camera(definition, options, observer_speed);
        mode_ = Mode::VisualWithCamera;
        frame.camera = &observer_camera_;
    }
}

void LevelPresentationSystems::update(sim::SimClock const& clock,
                                      double const seconds,
                                      LevelFrame& frame) {
    if (mode_ == Mode::SimulationOnly) {
        return;
    }

    frame.explosions = explosions_.update(clock, frame.events);
    frame.sparks = update_sparks(static_cast<float>(seconds), frame.events);
    update_hud(seconds, frame);
    if (mode_ == Mode::VisualWithCamera) {
        frame.camera = &observer_camera_;
    }
}

void LevelPresentationSystems::advance_camera(ObserverInput const& input, double const seconds) {
    if (mode_ == Mode::VisualWithCamera) {
        observer_camera_.advance(input, seconds);
    }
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
        auto tick{events.base_tick};
        std::uint32_t first{};
        for (auto const counts : events.ticks) {
            for (auto index{first}; index < counts.impacts; ++index) {
                auto const location{events.impact_locations[index]};
                auto const source{events.impact_sources[index]};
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
                                  .direction = events.impact_emission_directions[index],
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

void LevelPresentationSystems::initialize_hud(sim::HudSettings const settings, LevelFrame& frame) {
    hud_.configure(settings);
    hud_.initialise(frame.entity_counts, frame.player);
}

void LevelPresentationSystems::update_hud(double const seconds, LevelFrame& frame) {
    hud_.advance(seconds, frame.entity_counts, frame.player);
}

void LevelPresentationSystems::initialize_camera(levels::LevelDefinition const& definition,
                                                 levels::LaunchOptions const& options,
                                                 float const speed) {
    if (auto const& view{options.observer_camera}) {
        observer_camera_ = {
            {.rotation = to_quaternion(Rotator3d{view->orientation}), .location = view->position},
            speed};
        return;
    }

    auto const& camera{definition.camera()};
    assert(camera);
    auto const count{camera->target_entity_ids.size()};
    require(std::in_range<std::uint32_t>(count), "Too many camera targets");
    FrameArray<Vector3f> positions;
    positions.reserve(static_cast<std::uint32_t>(count));
    for (auto const& id : camera->target_entity_ids) {
        positions.add(definition.entity(id).position);
    }
    auto const pose{make_observer_camera_transform(
        positions.view(), camera->offset_direction, camera->distance)};
    assert(pose);
    observer_camera_ = {pose->transform, speed};
}
}
