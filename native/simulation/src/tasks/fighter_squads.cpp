#include <ioj/sim/tasks/fighter_squads.h>

#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_life_state.h>
#include <ioj/sim/profiling.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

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

using SquadCell = std::array<std::int64_t, 4>;

auto squad_cell(Team team, Vector3d position) -> SquadCell {
    return {static_cast<std::int64_t>(team),
            static_cast<std::int64_t>(std::floor(position.x() / grouping_distance)),
            static_cast<std::int64_t>(std::floor(position.y() / grouping_distance)),
            static_cast<std::int64_t>(std::floor(position.z() / grouping_distance))};
}

void group_arrivals(std::pmr::vector<FighterSquad>& squads,
                    std::uint32_t first,
                    std::span<LifeState const> life,
                    std::span<Team const> teams,
                    LocationTable::const_view_type positions,
                    std::pmr::memory_resource& scratch) {
    SANDBOX_PROFILE_PHASE("TaskManager/Group arriving fighters");
    auto const issued{static_cast<std::uint32_t>(life.size())};
    if (first == issued) {
        return;
    }

    struct Arrival {
        SquadCell cell;
        EntityId id;
    };
    struct Bucket {
        SquadCell cell;
        std::size_t begin;
        std::size_t end;
    };
    std::pmr::vector<Arrival> arrivals{&scratch};
    arrivals.reserve(issued - first);
    for (auto index{first}; index < issued; ++index) {
        if (life[index] == LifeState::Alive) {
            EntityId const id{index, EntityType::Fighter};
            arrivals.push_back({squad_cell(teams[index], Vector3d{positions[id]}), id});
        }
    }
    std::ranges::sort(arrivals, [](Arrival const& a, Arrival const& b) {
        return a.cell == b.cell ? a.id > b.id : a.cell < b.cell;
    });
    std::pmr::vector<Bucket> buckets{&scratch};
    for (std::size_t i{}; i < arrivals.size(); ++i) {
        if (buckets.empty() || buckets.back().cell != arrivals[i].cell) {
            buckets.push_back({arrivals[i].cell, i, i});
        }
        ++buckets.back().end;
    }

    auto fill = [&](FighterSquad& squad) {
        auto const origin{squad.centre};
        auto const cell{squad_cell(squad.team, origin)};
        auto take_nearby = [&](SquadCell const& key) {
            auto bucket{std::ranges::lower_bound(buckets, key, {}, &Bucket::cell)};
            if (bucket == buckets.end() || bucket->cell != key) {
                return;
            }

            auto i{bucket->end};
            while (i > bucket->begin && squad.count < FighterSquad::capacity) {
                --i;
                auto const id{arrivals[i].id};
                Vector3d const position{positions[id]};
                if (size_squared(origin - position) <= grouping_distance_squared) {
                    add_member(squad, id, position);
                    arrivals[i] = arrivals[--bucket->end];
                }
            }
        };
        take_nearby(cell);
        for (int z{-1}; z <= 1 && squad.count < FighterSquad::capacity; ++z) {
            for (int y{-1}; y <= 1 && squad.count < FighterSquad::capacity; ++y) {
                for (int x{-1}; x <= 1 && squad.count < FighterSquad::capacity; ++x) {
                    if (x != 0 || y != 0 || z != 0) {
                        take_nearby({cell[0], cell[1] + x, cell[2] + y, cell[3] + z});
                    }
                }
            }
        }
    };

    for (auto& squad : squads) {
        if (squad.count > 0 && squad.count < FighterSquad::capacity) {
            fill(squad);
        }
    }
    for (auto& bucket : buckets) {
        while (bucket.begin < bucket.end) {
            auto const seed{arrivals[--bucket.end].id};
            auto& squad{squads.emplace_back()};
            squad.team = teams[seed.index()];
            add_member(squad, seed, Vector3d{positions[seed]});
            fill(squad);
        }
    }
}
}

void FighterSquads::reconcile(EntityLedger const& ledger,
                              LocationTable const& locations,
                              std::pmr::memory_resource& scratch) {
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
                sum += Vector3d{positions[id]};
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

    group_arrivals(squads_, issued_fighters_, life, teams, positions, scratch);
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
            add_member(*receiver, member, Vector3d{positions[member]});
        }
        donor.count = 0;
        return true;
    });
}
}
