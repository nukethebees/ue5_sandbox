#include <SpaceGamePresentation/presentation/LevelPresentation.h>

#include "ExplosionEffectConversion.h"
#include <SpaceGamePresentation/entities/TeamColours.h>

#include <sandbox/profiling/scope.h>
#include <SandboxCoreEngine/VectorConversion.h>

#include <SandboxISMCComponent.h>

namespace ioj {
FLevelPresentation::FLevelPresentation(FLevelPresentationComponents const& components,
                                       FLevelVisualConfig visual_config,
                                       TOptional<FPlayerPresentationResources> player_resources,
                                       presentation::LevelFrame const& frame,
                                       FGameAudioFacade audio)
    : config{MoveTemp(visual_config)}
    , audio_{audio}
    , team_colours_{make_team_colours(config.presentation.team_colours)}
    , explosions_{*components.explosions}
    , sparks{*components.sparks}
    , lasers{*components.lasers, team_colours_}
    , capital_ships{*components.capital_ships,
                    *components.dying_capital_ships,
                    explosions_,
                    team_colours_}
    , capital_ship_fighters{*components.fighters, team_colours_}
    , turrets{*components.turrets, team_colours_} {
    check(player_resources.IsSet() == frame.player.has_value());
    if (player_resources.IsSet()) {
        player_.Emplace(
            player_resources.GetValue(), config.presentation.player_ship, *frame.player);
    }
    capital_ship_fighters.enable_target_debug_drawing =
        config.presentation.debug_visibility.fighter_debug_targets();
    capital_ship_fighters.enable_ship_location_debug_drawing =
        config.presentation.debug_visibility.fighter_debug_locations();
    turrets.draw_target_arrows_enabled =
        config.presentation.debug_visibility.turret_debug_targets();
    turrets.draw_debug_entity_info_enabled =
        config.presentation.debug_visibility.turret_debug_entities();
    lasers.set_actor_config(&config.laser_projectiles);
    lasers.set_spark_effects(sparks);
    capital_ships.set_actor_config(&config.capital_ships, config.presentation.capital_ships);
    capital_ship_fighters.set_actor_config(&config.fighters);
    turrets.set_actor_config(&config.turrets, config.presentation.turrets);

    lasers.clear_runtime_state_presentation();
    capital_ships.clear_runtime_state_presentation();
    capital_ship_fighters.clear_runtime_state_presentation();
    turrets.clear_runtime_state_presentation();
    capital_ships.begin_play_presentation(frame.capitals(), frame.capital_rotations);
    capital_ship_fighters.begin_play_presentation(
        frame.fighters(), frame.fighter_aim, frame.fighter_targets);
    turrets.begin_play_presentation(frame.turrets(), frame.turret_rotations);
    lasers.begin_play_presentation(frame.lasers, config.laser_instance_reserve);
}

void FLevelPresentation::play_death_effects(presentation::FrameEvents const& events) {
    auto const count{events.victims.size()};
    check(count == events.death_locations.size());
    player_deaths_.Reset();
    fighter_deaths_.Reset();
    turret_deaths_.Reset();

    auto const& styles{config.presentation};
    auto const turret_offset{to_unreal(styles.turrets.death_effect_offset)};
    for (std::size_t row{}; row < count; ++row) {
        auto const location{to_unreal(events.death_locations[row])};
        audio_.play_entity_death(FVector{location});
        switch (events.victims[row].entity_type()) {
            case sim::EntityType::PlayerShip:
                player_deaths_.Add(location);
                break;
            case sim::EntityType::Fighter:
                fighter_deaths_.Add(location);
                break;
            case sim::EntityType::Turret:
                turret_deaths_.Add(location + turret_offset);
                break;
            case sim::EntityType::CapitalShip:
                break;
        }
    }

    explosions_.spawn_explosions(player_deaths_, to_unreal(styles.player_ship.death_explosion));
    explosions_.spawn_explosions(fighter_deaths_, to_unreal(styles.fighters.death_explosion));
    explosions_.spawn_explosions(turret_deaths_, to_unreal(styles.turrets.death_explosion));
}

void FLevelPresentation::tick(float const dt, presentation::LevelFrame const& frame) {
    SANDBOX_PROFILE_SCOPE("FLevelPresentation::tick");
    capital_ships.advance_death_clock(dt);
    if (frame.events.ticks.empty()) {
        capital_ships.publish_due_explosions();
        sparks.commit(dt);
        return;
    }

    for (auto const event : frame.events.player) {
        if (event == sim::player::PlayerEventKind::ShotFired) {
            audio_.play_player_laser();
        }
    }
    play_death_effects(frame.events);
    if (player_.IsSet()) {
        player_->tick(*frame.player, frame.events.player);
    }
    auto const& events{frame.events};
    capital_ships.update_visual_data(events.capital_changes);
    capital_ships.publish_due_explosions();
    turrets.update_visual_data(events.turret_changes);
    capital_ship_fighters.update_visual_data(frame.fighters(), frame.fighter_aim);
    lasers.update_ismc(frame.lasers);
    lasers.queue_hit_sparks(events.impacts,
                            events.base_tick,
                            events.ticks,
                            config.presentation.laser_projectiles.impact_sparks);
    capital_ships.validate_array_sizes(static_cast<int32>(frame.capitals().num()));
    turrets.validate_array_sizes(static_cast<int32>(frame.turrets().num()));
    lasers.end_tick_presentation();
    capital_ship_fighters.commit_visual_data(frame.fighters().locations, frame.fighter_targets);
    turrets.draw_debugging_shapes(frame.turrets(), frame.turret_targets);
    sparks.commit(dt);
}

} // namespace ioj
