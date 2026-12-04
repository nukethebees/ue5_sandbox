#pragma once

#include <cstdint>
#include <limits>
#include <vector>

namespace ioj::sim::tasks {
class InfluenceGrid;
}

namespace ioj {
class DiagnosticsInfluence {
  public:
    static constexpr auto invalid_revision{std::numeric_limits<std::uint64_t>::max()};

    void draw(sim::tasks::InfluenceGrid const& grid);
    void reset_cache() { revision_ = invalid_revision; }

  private:
    void rebuild(sim::tasks::InfluenceGrid const& grid);

    int team_{};
    int field_{};
    int projection_{};
    int slice_{};
    float threshold_{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
    bool auto_range_{true};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    float colour_range_[2]{0.f, 1.f};
    std::uint64_t revision_{invalid_revision};
    std::vector<float> plane_;
    std::vector<float> xs_;
    std::vector<float> ys_;
    std::vector<float> zs_;
    std::vector<std::uint32_t> colours_;
};
}
