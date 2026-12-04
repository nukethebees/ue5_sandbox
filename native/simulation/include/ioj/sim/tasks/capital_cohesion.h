#pragma once

#include <ioj/math_types.h>
#include <ioj/sim/entities/entity_id.h>

#include <cstdint>
#include <memory_resource>
#include <optional>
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
    auto goal(EntityId capital) const -> std::optional<Vector3d> {
        if (capital.index() >= goals_.size() || goals_[capital.index()].order == Order::None) {
            return std::nullopt;
        }
        return goals_[capital.index()].position;
    }
    auto speed() const -> double { return speed_; }

  private:
    enum class Order : std::uint8_t { None, Regroup, Stop };
    struct Goal {
        Vector3d position{};
        Order order{};
    };

    std::pmr::vector<Goal> goals_;
    double speed_{};
};
}
