#include <ioj/sim/tasks/fighter_squads.h>

#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_life_state.h>
#include <ioj/sim/profiling.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cassert>
#include <limits>
#include <utility>

namespace ioj::sim::tasks {
namespace fighter_squad_detail {
inline constexpr double grouping_distance{50'000.0};
inline constexpr double grouping_distance_squared{grouping_distance * grouping_distance};
inline constexpr std::uint32_t merge_threshold{4};

void add_member(FighterSquad& squad, EntityId id, Vector3d position) {
    assert(squad.count < FighterSquad::capacity);
    squad.members[squad.count++] = id;
    squad.centre += (position - squad.centre) / static_cast<double>(squad.count);
}

auto nearest_receiver(std::span<FighterSquad> squads,
                      Team team,
                      Vector3d position,
                      std::uint32_t seats,
                      FighterSquad const* donor = nullptr) -> FighterSquad* {
    FighterSquad* best{};
    auto nearest{std::numeric_limits<double>::infinity()};
    for (auto& squad : squads) {
        if (&squad == donor || squad.team != team || squad.count == 0 ||
            squad.count + seats > FighterSquad::capacity) {
            continue;
        }

        auto const distance{size_squared(squad.centre - position)};
        if (distance <= grouping_distance_squared && distance < nearest) {
            best = &squad;
            nearest = distance;
        }
    }

    return best;
}

void group_arrivals(std::pmr::vector<FighterSquad>& squads,
                    std::uint32_t first,
                    std::span<LifeState const> life,
                    std::span<Team const> teams,
                    LocationTable::const_view_type positions) {
    SANDBOX_PROFILE_PHASE("TaskManager/Group arriving fighters");
    std::vector<EntityId> unassigned;
    auto const issued{static_cast<std::uint32_t>(life.size())};
    for (auto index{first}; index < issued; ++index) {
        if (life[index] != LifeState::Alive) {
            continue;
        }

        EntityId const id{index, EntityType::Fighter};
        auto const position{positions[id]};
        if (auto* squad{nearest_receiver(squads, teams[index], position, 1)}) {
            add_member(*squad, id, position);
        } else {
            unassigned.push_back(id);
        }
    }

    // Arrivals are in ascending ID order, which also breaks equal-distance ties.
    for (auto& entry : unassigned) {
        if (!entry.is_valid()) {
            continue;
        }

        auto const seed{std::exchange(entry, EntityId{})};
        auto const origin{positions[seed]};
        auto& squad{squads.emplace_back()};
        squad.team = teams[seed.index()];
        add_member(squad, seed, origin);
        while (squad.count < FighterSquad::capacity) {
            EntityId* best{};
            auto nearest{std::numeric_limits<double>::infinity()};
            for (auto& candidate : unassigned) {
                if (!candidate.is_valid() || teams[candidate.index()] != squad.team) {
                    continue;
                }

                auto const distance{size_squared(positions[candidate] - origin)};
                if (distance <= grouping_distance_squared && distance < nearest) {
                    best = &candidate;
                    nearest = distance;
                }
            }

            if (!best) {
                break;
            }

            auto const id{std::exchange(*best, EntityId{})};
            add_member(squad, id, positions[id]);
        }
    }
}
}

void FighterSquads::reconcile(EntityLedger const& ledger, LocationTable const& locations) {
    using namespace fighter_squad_detail;
    constexpr auto type{EntityType::Fighter};
    constexpr auto offset{entity_identity_offsets[type]};
    auto const issued{ledger.issued_counts()[type]};
    auto const history{ledger.history()};
    auto const life{history.life_state().subspan(offset, issued)};
    auto const teams{history.teams().subspan(offset, issued)};
    auto const positions{locations.const_view<type>()};

    auto const squad_count{squads_.size()};
    for (std::size_t index{}; index < squad_count; ++index) {
        auto& squad{squads_[index]};
        auto const previous_count{squad.count};
        std::uint32_t survivors{};
        Vector3d sum{};
        for (auto const id : squad.live_members()) {
            if (life[id.index()] == LifeState::Alive) {
                squad.members[survivors++] = id;
                sum += positions[id];
            }
        }

        squad.count = survivors;
        if (survivors == 0) {
            continue;
        }

        squad.centre = sum / static_cast<double>(survivors);
        if (survivors < previous_count && survivors < merge_threshold &&
            !std::ranges::contains(merge_queue_, index)) {
            merge_queue_.push_back(index);
        }
    }

    group_arrivals(squads_, issued_fighters_, life, teams, positions);
    issued_fighters_ = issued;

    std::erase_if(merge_queue_, [&](std::size_t id) {
        auto& donor{squads_[id]};
        if (donor.count == 0 || donor.count >= merge_threshold) {
            return true;
        }

        auto* receiver{nearest_receiver(squads_, donor.team, donor.centre, donor.count, &donor)};
        if (!receiver) {
            return false;
        }

        for (auto member : donor.live_members()) {
            add_member(*receiver, member, positions[member]);
        }
        donor.count = 0;
        return true;
    });
}
}
