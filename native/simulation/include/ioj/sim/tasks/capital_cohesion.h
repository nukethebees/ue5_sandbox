#pragma once

#include <ioj/math_types.h>
#include <ioj/sim/entities/entity_id.h>

#include <memory_resource>
#include <vector>

namespace ioj::sim {
class LevelReadAccess;
}

namespace ioj::sim::tasks {
class InfluenceGrid;

class CapitalCohesion {
  public:
    explicit CapitalCohesion(std::pmr::memory_resource& memory)
        : goals_{&memory} {}

    void plan(LevelReadAccess const& level, InfluenceGrid const& influence);
    auto goal(EntityId capital, Vector3d current) const -> Vector3d {
        return capital.index() < goals_.size() ? goals_[capital.index()] : current;
    }
    auto speed() const -> double { return speed_; }

  private:
    std::pmr::vector<Vector3d> goals_;
    double speed_{};
};
}
