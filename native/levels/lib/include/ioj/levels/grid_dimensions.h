#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

namespace ioj::levels {
// Return zero for non-positive/non-finite inputs or an unrepresentable dimension.
[[nodiscard]] inline auto grid_axis_count(float const extent, float const cell) noexcept
    -> std::int32_t {
    if (!std::isfinite(extent) || !std::isfinite(cell) || extent <= 0.0f || cell <= 0.0f) {
        return 0;
    }
    auto const count{std::ceil(static_cast<double>(extent) / cell)};
    if (count > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
        return 0;
    }
    return static_cast<std::int32_t>(count);
}
[[nodiscard]] constexpr auto
    dense_grid_cell_count_fits(std::int32_t x, std::int32_t y, std::int32_t z) noexcept -> bool {
    return x > 0 && y > 0 && z > 0 &&
           static_cast<std::int64_t>(x) * y <= std::numeric_limits<std::int32_t>::max() / z;
}

// Two uint32 directories share a 256 MiB budget.
inline constexpr std::uint64_t max_chunk_directory_entries{256ULL * 1024 * 1024 / 8};

[[nodiscard]] constexpr auto chunk_axis_count(std::int32_t cells, std::uint32_t side) noexcept
    -> std::uint32_t {
    return 1u + (static_cast<std::uint32_t>(cells) - 1u) / side;
}

[[nodiscard]] constexpr auto chunk_directory_fits(std::int32_t x,
                                                  std::int32_t y,
                                                  std::int32_t z,
                                                  std::uint32_t side) noexcept -> bool {
    if (x <= 0 || y <= 0 || z <= 0 || side < 2 || side > 64 || (side & (side - 1)) != 0) {
        return false;
    }
    auto const plane{std::uint64_t{chunk_axis_count(x, side)} * chunk_axis_count(y, side)};
    return plane <= max_chunk_directory_entries / chunk_axis_count(z, side);
}
}
