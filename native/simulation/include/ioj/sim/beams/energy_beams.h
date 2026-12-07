#pragma once

#include <ioj/sim/beam_segment.h>
#include <ioj/sim/beams/beam_endpoint_updates.h>
#include <ioj/sim/beams/beam_position_updates.h>
#include <ioj/sim/beams/beam_types.h>
#include <ioj/sim/beams/energy_beam_rows.h>
#include <ioj/sim/entities/entity_id.h>

#include <cstdint>
#include <memory_resource>
#include <vector>

namespace ioj::sim::beams {
class EnergyBeams {
  public:
    explicit EnergyBeams(std::pmr::memory_resource& memory);

    auto start(BeamStyle style,
               EntityId source,
               BeamSegment const& segment,
               EntityId target = {},
               float damage_per_second = 0.f) -> BeamId;
    void stop(BeamId id);
    void set_start(BeamId id, Vector3f position);
    void set_end(BeamId id, Vector3f position);
    void set_endpoints(BeamId id, Vector3f start, Vector3f end);
    void update_endpoints(BeamId id, Vector3f start, Vector3f end);
    void apply_commands();

    void set_contact(BeamId id, Vector3f impact, bool visible);
    auto segment(BeamId id) const -> BeamSegment;
    auto target(BeamId id) const -> EntityId;
    auto rows() const -> EnergyBeamRows::CompactConstView { return live_.const_view(); }

  private:
    EnergyBeamRows live_;
    std::pmr::vector<std::uint32_t> row_by_id_;
    std::pmr::vector<BeamId> free_ids_;

    EnergyBeamRows starts_;
    std::pmr::vector<BeamId> stops_;
    BeamPositionUpdates start_updates_;
    BeamPositionUpdates end_updates_;
    BeamEndpointUpdates endpoint_updates_;
};
}
