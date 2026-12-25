#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/settings/spark_range_endpoints.h>

#include <algorithm>
#include <cassert>

namespace ioj::presentation {
class SparkScalarRange {
  public:
    SparkScalarRange() = default;
    SparkScalarRange(float first, float second) noexcept {
        assert(NonNegativeFinite<float>::valid(first) && NonNegativeFinite<float>::valid(second));
        endpoints_ = {std::min(first, second), std::max(first, second)};
    }

    bool operator==(SparkScalarRange const&) const = default;

    auto min() const -> float { return endpoints_.min; }
    auto max() const -> float { return endpoints_.max; }
    auto ref() const& -> SparkRangeEndpoints const& { return endpoints_; }
    auto ref() const&& -> SparkRangeEndpoints const& = delete;

  private:
    SparkRangeEndpoints endpoints_{};
};
}
