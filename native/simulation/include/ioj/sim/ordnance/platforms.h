#pragma once

#include <ioj/sim/ordnance/missile_launch.h>
#include <ioj/sim/ordnance/settings.h>

#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::settings {
struct EntityGeometry;
}

namespace ioj::sim {
class LevelReadAccess;
struct EntityTables;
}

namespace ioj::sim::ordnance {
class MissilePlatforms {
  public:
    MissilePlatforms(Settings const& settings,
                     ioj::settings::EntityGeometry const& geometry,
                     std::pmr::memory_resource& memory);

    void prepare(LevelReadAccess level, float dt);
    auto ready() const -> std::span<ReadyPlatform const> { return ready_; }
    auto pending_launches() const -> std::span<MissileLaunch const> { return launches_; }
    void aim_and_launch(LevelReadAccess level,
                        EntityTables& tables,
                        float dt,
                        std::span<MissileOrder const> orders);

  private:
    enum class Phase : std::uint8_t { Offline, Charging, Ready, Aiming };
    struct Platform {
        Phase phase{};
        EntityId target{};
        double remaining{};
    };

    Settings settings_;
    Transform3d fire_socket_;
    std::pmr::vector<Platform> platforms_;
    std::pmr::vector<ReadyPlatform> ready_;
    std::pmr::vector<MissileLaunch> launches_;
};
}
