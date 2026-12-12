#include <ioj/levels/minefield.h>

#include <ioj/vector_value_math.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ioj::levels {
namespace {
struct Lattice {
    std::array<std::uint32_t, 3> counts{};
    Vector3f spacing{};
};

auto lattice(Vector3f available, Vector3f minimum, float pitch) -> Lattice {
    Lattice result;
    for (std::size_t axis{}; axis < 3; ++axis) {
        auto const step{std::max(minimum[axis], pitch)};
        result.spacing[axis] = step;
        result.counts[axis] = 1U + static_cast<std::uint32_t>(2.f * available[axis] / step);
    }
    return result;
}

auto candidates(Minefield const& field,
                Vector3f half,
                Lattice const& grid,
                std::vector<Vector3f>* output) -> std::uint64_t {
    auto const [nx, ny, nz]{grid.counts};
    auto const offset = [](std::uint32_t i, std::uint32_t n, float step) {
        return (static_cast<float>(i) - 0.5f * static_cast<float>(n - 1)) * step;
    };
    std::uint64_t count{};
    for (std::uint32_t z{}; z < nz; ++z) {
        for (std::uint32_t y{}; y < ny; ++y) {
            for (std::uint32_t x{}; x < nx; ++x) {
                Vector3f const p{offset(x, nx, grid.spacing.x()),
                                 offset(y, ny, grid.spacing.y()),
                                 offset(z, nz, grid.spacing.z())};
                if (field.shape == MinefieldShape::Sphere) {
                    Vector3f const corner{std::abs(p.x()) + half.x(),
                                          std::abs(p.y()) + half.y(),
                                          std::abs(p.z()) + half.z()};
                    if (size_squared(corner) > field.radius * field.radius) {
                        continue;
                    }
                }
                ++count;
                if (output != nullptr) {
                    output->push_back(p);
                } else if (count == field.count) {
                    return count;
                }
            }
        }
    }
    return count;
}

// A sphere can admit more boxes with a centred row than with two rows straddling its centre.
auto fitting_lattice(Minefield const& field, Vector3f half, Lattice grid, Lattice& best) -> bool {
    auto const variants{field.shape == MinefieldShape::Sphere ? 8U : 1U};
    std::uint64_t largest{};
    best = grid;
    for (unsigned mask{}; mask < variants; ++mask) {
        auto shifted{grid};
        for (std::size_t axis{}; axis < 3; ++axis) {
            if ((mask & (1U << axis)) != 0) {
                --shifted.counts[axis];
            }
        }
        auto const count{candidates(field, half, shifted, nullptr)};
        if (count >= field.count) {
            best = shifted;
            return true;
        }
        if (count > largest) {
            largest = count;
            best = shifted;
        }
    }
    return false;
}
}

auto minefield_positions(Minefield const& field, settings::MeshBounds const& mine)
    -> std::vector<Vector3f> {
    auto const r{field.radius};
    auto const extent{field.shape == MinefieldShape::Sphere ? Vector3f{r, r, r}
                                                            : field.half_extents};
    auto const half{mine.half_extents};
    auto const available{extent - half};
    if (field.count == 0 || available.x() < 0 || available.y() < 0 || available.z() < 0 ||
        half.x() <= 0 || half.y() <= 0 || half.z() <= 0) {
        return {};
    }

    // Touching boxes count as overlaps. Leave one centimetre between neighbours.
    auto const minimum{half * 2.f + Vector3f{1.f, 1.f, 1.f}};
    Lattice best;
    float low{};
    auto high{2.f * std::max({extent.x(), extent.y(), extent.z()}) + 1.f};
    for (int iteration{}; iteration < 24; ++iteration) {
        auto const pitch{(low + high) * 0.5f};
        auto const grid{lattice(available, minimum, pitch)};
        Lattice fit;
        if (fitting_lattice(field, half, grid, fit)) {
            low = pitch;
            best = fit;
        } else {
            high = pitch;
        }
    }

    if (low == 0.f) {
        fitting_lattice(field, half, lattice(available, minimum, 0.f), best);
    }
    std::vector<Vector3f> positions;
    auto const total{candidates(field, half, best, &positions)};
    auto const keep{std::min<std::uint64_t>(field.count, total)};
    for (std::uint64_t i{}; i < keep; ++i) {
        auto const source{(i * total + total / 2) / keep};
        positions[i] = field.position + positions[source] - mine.centre;
    }
    positions.resize(keep);
    return positions;
}
}
