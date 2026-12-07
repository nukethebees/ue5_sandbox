#include <ioj/sim/beams/energy_beams.h>

#include <ioj/column_math.h>

namespace ioj::sim::beams {
EnergyBeams::EnergyBeams(std::pmr::memory_resource& memory)
    : live_{memory}
    , row_by_id_{&memory}
    , free_ids_{&memory}
    , starts_{memory}
    , stops_{&memory}
    , start_updates_{memory}
    , end_updates_{memory}
    , endpoint_updates_{memory} {}

auto EnergyBeams::start(BeamStyle style,
                        EntityId source,
                        BeamSegment const& segment,
                        EntityId target,
                        float damage_per_second) -> BeamId {
    BeamId id{};
    if (free_ids_.empty()) {
        id = BeamId{static_cast<std::uint32_t>(row_by_id_.size())};
        row_by_id_.emplace_back();
    } else {
        id = free_ids_.back();
        free_ids_.pop_back();
    }

    starts_.add(id,
                style,
                source,
                target,
                segment.team,
                segment.radius,
                damage_per_second,
                segment.start,
                segment.end,
                segment.end,
                static_cast<std::uint8_t>(style != BeamStyle::Attack));
    return id;
}
void EnergyBeams::stop(BeamId id) {
    stops_.push_back(id);
}
void EnergyBeams::set_start(BeamId id, Vector3f position) {
    start_updates_.add(id, position);
}
void EnergyBeams::set_end(BeamId id, Vector3f position) {
    end_updates_.add(id, position);
}
void EnergyBeams::set_endpoints(BeamId id, Vector3f start, Vector3f end) {
    endpoint_updates_.add(id, start, end);
}
void EnergyBeams::update_endpoints(BeamId id, Vector3f start, Vector3f end) {
    auto const previous{segment(id)};
    if (previous.start != start && previous.end != end) {
        set_endpoints(id, start, end);
    } else if (previous.start != start) {
        set_start(id, start);
    } else if (previous.end != end) {
        set_end(id, end);
    }
}
void EnergyBeams::apply_commands() {
    auto const first{live_.num()};
    auto const pending{starts_.const_view()};
    for (std::uint32_t i{}; i < pending.num(); ++i) {
        row_by_id_[pending.ids()[i].value()] = first + i;
    }
    live_.append_from(pending);
    starts_.reset();

    auto const live{live_.view().resolve()};
    auto const update_end = [&](std::uint32_t row, Vector3f end) {
        set_vector(live.view_ends(), row, end);
        if (live.styles()[row] != BeamStyle::Attack) {
            set_vector(live.view_visible_ends(), row, end);
        }
    };
    auto const starts{start_updates_.const_view().resolve()};
    for (std::uint32_t i{}; i < starts.num(); ++i) {
        auto const row{row_by_id_[starts.ids()[i].value()]};
        set_vector(live.view_starts(), row, vector_at(starts.view_positions(), i));
    }
    start_updates_.reset();

    auto const ends{end_updates_.const_view().resolve()};
    for (std::uint32_t i{}; i < ends.num(); ++i) {
        auto const row{row_by_id_[ends.ids()[i].value()]};
        update_end(row, vector_at(ends.view_positions(), i));
    }
    end_updates_.reset();

    auto const both{endpoint_updates_.const_view().resolve()};
    for (std::uint32_t i{}; i < both.num(); ++i) {
        auto const row{row_by_id_[both.ids()[i].value()]};
        set_vector(live.view_starts(), row, vector_at(both.view_starts(), i));
        update_end(row, vector_at(both.view_ends(), i));
    }
    endpoint_updates_.reset();

    for (auto const id : stops_) {
        auto const row{row_by_id_[id.value()]};
        auto const moved{live_.const_view().ids()[live_.num() - 1]};
        row_by_id_[moved.value()] = row;
        live_.remove_at_swap(row, 1);
        free_ids_.push_back(id);
    }
    stops_.clear();
}

void EnergyBeams::set_contact(BeamId id, Vector3f impact, bool visible) {
    auto const row{row_by_id_[id.value()]};
    auto const view{live_.view()};
    set_vector(view.view_visible_ends(), row, impact);
    view.visible()[row] = static_cast<std::uint8_t>(visible);
}
auto EnergyBeams::segment(BeamId id) const -> BeamSegment {
    auto const row{row_by_id_[id.value()]};
    auto const view{rows()};
    return {vector_at(view.view_starts(), row),
            vector_at(view.view_ends(), row),
            view.teams()[row],
            view.radii()[row]};
}
auto EnergyBeams::target(BeamId id) const -> EntityId {
    return rows().targets()[row_by_id_[id.value()]];
}
}
