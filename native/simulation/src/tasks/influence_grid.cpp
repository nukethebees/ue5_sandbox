#include <ioj/sim/tasks/influence_grid.h>

#include <ioj/enum_traits.h>
#include <ioj/require.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/sim_clock.h>
#include <ioj/sim/sim_time.h>
#include <ioj/sim/tasks/entity_force.h>
#include <ioj/team_relationships.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <initializer_list>
#include <limits>

namespace ioj::sim::tasks {
void InfluenceGrid::initialise(settings::InfluenceGrid const& config) {
    settings_ = config;
    std::size_t count{1};
    constexpr auto layer_count{influence_field_count * influence_team_slots};
    for (std::size_t axis{}; axis < 3; ++axis) {
        double const extent{config.level_size[axis]};
        double const step{config.cell_size[axis]};
        require(std::isfinite(extent) && extent > 0 && std::isfinite(step) && step > 0,
                "Influence grid level-size and cell-size must be finite and positive on each axis");
        auto const axis_count{std::ceil(extent / step)};
        require(axis_count <= std::numeric_limits<std::int32_t>::max(),
                "Influence grid dimension exceeds the coordinate range");
        dimensions_[axis] = static_cast<std::int32_t>(axis_count);
        origin_[axis] = -0.5 * extent;
        auto const length{static_cast<std::size_t>(dimensions_[axis])};
        require(count <= values_.max_size() / layer_count / length,
                "Influence grid cell count exceeds storage range");
        count *= length;
    }

    cell_count_ = count;
    values_.assign(count * layer_count, 0.f);
    raw_combat_losses_.assign(count * enum_count<Team>(), 0.f);
    teams_with_losses_.fill(false);
    accounted_kills_ = 0;
    previous_loss_time_ = 0.;
    out_of_volume_count_ = 0;
    revision_ = 0;
}

auto InfluenceGrid::cell_index(Vector3d const position) const -> std::optional<std::size_t> {
    Coordinates coordinates{};
    for (std::size_t axis{}; axis < 3; ++axis) {
        if (!(position[axis] >= origin_[axis] && position[axis] < -origin_[axis])) {
            return std::nullopt;
        }
        coordinates[axis] = std::min(dimensions_[axis] - 1,
                                     static_cast<std::int32_t>((position[axis] - origin_[axis]) /
                                                               settings_.cell_size[axis]));
    }
    return index_at(coordinates);
}

auto InfluenceGrid::index_at(Coordinates const coordinates) const -> std::size_t {
    for (std::size_t axis{}; axis < 3; ++axis) {
        assert(coordinates[axis] >= 0 && coordinates[axis] < dimensions_[axis]);
    }
    return (static_cast<std::size_t>(coordinates.z()) * dimensions_.y() + coordinates.y()) *
               dimensions_.x() +
           coordinates.x();
}

auto InfluenceGrid::cell_coordinates(std::size_t const index) const -> Coordinates {
    assert(index < cell_count_);
    auto const row{index / dimensions_.x()};
    return {index % dimensions_.x(), row % dimensions_.y(), row / dimensions_.y()};
}

auto InfluenceGrid::cell_centre(std::size_t const index) const -> Vector3d {
    auto const coordinates{cell_coordinates(index)};
    auto const step{cell_size()};
    Vector3d centre{};
    for (std::size_t axis{}; axis < 3; ++axis) {
        auto const lower{origin_[axis] + step[axis] * coordinates[axis]};
        auto const upper{std::min(lower + step[axis], -origin_[axis])};
        centre[axis] = (lower + upper) * 0.5;
    }
    return centre;
}

auto InfluenceGrid::contribution_weight(std::size_t const source,
                                        std::size_t const destination) const -> float {
    auto const from{cell_coordinates(source)};
    auto const to{cell_coordinates(destination)};
    float weight{1.f};
    for (std::size_t axis{}; axis < 3; ++axis) {
        auto const distance{std::abs(from[axis] - to[axis])};
        if (distance > 1) {
            return 0.f;
        }
        if (distance == 1) {
            weight *= 0.5f;
        }
    }
    return weight;
}

void InfluenceGrid::measure(EntityLedger const& ledger, EntityTables const& tables) {
    std::ranges::fill(values_, 0.f);
    out_of_volume_count_ = 0;
    active_teams_.fill(false);
    auto const history{ledger.history()};
    auto const states{history.life_state()};
    auto const teams{history.teams()};
    auto const& issued{ledger.issued_counts()};
    for (auto const type : EnumTraits<EntityType>::values) {
        if (is_unowned(type)) {
            continue;
        }
        auto const locations{tables.locations.const_view(type)};
        auto const offset{entity_identity_offsets[type]};
        auto const count{issued[type]};
        auto const force{static_cast<float>(entity_force[type])};
        for (std::uint32_t ordinal{}; ordinal < count; ++ordinal) {
            auto const row{offset + ordinal};
            if (states[row] != LifeState::Alive) {
                continue;
            }
            auto const index{cell_index(Vector3d{locations[EntityId{ordinal, type}]})};
            if (!index) {
                ++out_of_volume_count_;
                continue;
            }

            auto const team{teams[row]};
            active_teams_[team] = true;
            mutable_field_values(InfluenceField::Population, team)[*index] += 1.f;
            if (type == EntityType::Fighter || type == EntityType::Turret ||
                type == EntityType::PlayerShip || type == EntityType::CapitalShip ||
                type == EntityType::TubeSpinner) {
                mutable_field_values(InfluenceField::CombatStrength, team)[*index] += force;
            }
            if (type == EntityType::CapitalShip) {
                mutable_field_values(InfluenceField::CapitalStrength, team)[*index] += force;
            } else if (type == EntityType::Fighter) {
                mutable_field_values(InfluenceField::FighterStrength, team)[*index] += force;
            }
        }
    }
}

void InfluenceGrid::update_combat_losses(EntityLedger const& ledger,
                                         TeamRelationships const& relationships,
                                         SimClock const& clock) {
    auto const raw_losses{[this](Team team) {
        return std::span{raw_combat_losses_}.subspan(static_cast<std::size_t>(team) * cell_count_,
                                                     cell_count_);
    }};
    auto const now{clock.simulation_time()};
    auto const decay{static_cast<float>(
        std::exp2((previous_loss_time_ - now) / settings_.loss_half_life_seconds))};
    previous_loss_time_ = now;
    for (auto team : EnumTraits<Team>::values) {
        if (teams_with_losses_[team]) {
            for (float& loss : raw_losses(team)) {
                loss *= decay;
            }
        }
    }

    auto const history{ledger.history()};
    auto const teams{history.teams()};
    auto const ticks{history.death_ticks()};
    auto const positions{history.death_locations()};
    auto const kills{ledger.combat_kills()};
    for (auto const kill : kills.subspan(accounted_kills_)) {
        if (is_unowned(kill.victim.entity_type()) || is_unowned(kill.killer.entity_type())) {
            continue;
        }
        auto const victim{ledger.history_index(kill.victim)};
        auto const team{teams[victim]};
        if (!relationships.hostile(team, teams[ledger.history_index(kill.killer)])) {
            continue;
        }
        if (auto const cell{cell_index(Vector3d{positions[victim]})}) {
            auto const death_time{simulation_time(ticks[victim], clock.tick_period())};
            raw_losses(team)[*cell] += static_cast<float>(
                std::exp2((death_time - now) / settings_.loss_half_life_seconds));
            teams_with_losses_[team] = true;
        }
    }
    accounted_kills_ = kills.size();

    auto shared{mutable_field_values(InfluenceField::RecentCombatLosses)};
    for (auto team : EnumTraits<Team>::values) {
        if (!teams_with_losses_[team]) {
            continue;
        }
        auto values{mutable_field_values(InfluenceField::RecentCombatLosses, team)};
        std::ranges::copy(raw_losses(team), values.begin());
        for (std::size_t axis{}; axis < 3; ++axis) {
            smooth_axis(values, axis);
        }
        for (std::size_t i{}; i < cell_count_; ++i) {
            shared[i] += values[i];
        }
    }
}

void InfluenceGrid::calculate_influence() {
    for (auto const team : EnumTraits<Team>::values) {
        if (!active_teams_[team]) {
            continue;
        }
        for (auto const field : {InfluenceField::Population,
                                 InfluenceField::CapitalStrength,
                                 InfluenceField::FighterStrength,
                                 InfluenceField::CombatStrength}) {
            auto values{mutable_field_values(field, team)};
            for (std::size_t axis{}; axis < 3; ++axis) {
                smooth_axis(values, axis);
            }
            auto shared{mutable_field_values(field)};
            for (std::size_t i{}; i < cell_count_; ++i) {
                shared[i] += values[i];
            }
        }
        auto const capitals{field_values(InfluenceField::CapitalStrength, team)};
        auto const fighters{field_values(InfluenceField::FighterStrength, team)};
        auto desired{mutable_field_values(InfluenceField::DesiredFighterStrength, team)};
        auto deficit{mutable_field_values(InfluenceField::ProtectionDeficit, team)};
        auto shared_desired{mutable_field_values(InfluenceField::DesiredFighterStrength)};
        auto shared_deficit{mutable_field_values(InfluenceField::ProtectionDeficit)};
        for (std::size_t i{}; i < cell_count_; ++i) {
            desired[i] = settings_.fighter_protection_ratio * capitals[i];
            deficit[i] = desired[i] - fighters[i];
            shared_desired[i] += desired[i];
            shared_deficit[i] += deficit[i];
        }
    }
    ++revision_;
}

auto InfluenceGrid::mutable_field_values(InfluenceField const field, std::optional<Team> const team)
    -> std::span<float> {
    return std::span{values_}.subspan(influence_field_offset(cell_count_, field, team),
                                      cell_count_);
}

void InfluenceGrid::smooth_axis(std::span<float> const values, std::size_t const axis) const {
    auto const axis_length{static_cast<std::size_t>(dimensions_[axis])};
    if (axis_length <= 1) {
        return;
    }
    std::size_t stride{1};
    for (std::size_t i{}; i < axis; ++i) {
        stride *= static_cast<std::size_t>(dimensions_[i]);
    }
    auto const block_size{stride * axis_length};
    for (std::size_t block{}; block < cell_count_; block += block_size) {
        for (std::size_t lane{}; lane < stride; ++lane) {
            float previous{};
            for (std::size_t offset{}; offset < axis_length; ++offset) {
                auto const index{block + lane + offset * stride};
                auto const original{values[index]};
                auto const next{offset + 1 < axis_length ? values[index + stride] : 0.f};
                values[index] += 0.5f * (previous + next);
                previous = original;
            }
        }
    }
}

void InfluenceGrid::commit_force(std::size_t const index, Team const team, float const force) {
    assert(index < cell_count_);
    mutable_field_values(InfluenceField::CommittedDefence, team)[index] += force;
    mutable_field_values(InfluenceField::CommittedDefence)[index] += force;
}
void InfluenceGrid::add_guard_demand(std::size_t index, Team team, float force) {
    for (auto field : {InfluenceField::DesiredFighterStrength, InfluenceField::ProtectionDeficit}) {
        mutable_field_values(field, team)[index] += force;
        mutable_field_values(field)[index] += force;
    }
}
}
