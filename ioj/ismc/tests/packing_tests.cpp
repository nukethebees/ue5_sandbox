#include "ioj/ismc/packing.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <random>
#include <span>
#include <vector>

namespace ioj::ismc::packing_tests {
struct Inputs {
    std::vector<std::array<float, 3>> positions;
    std::vector<std::array<float, 4>> rotations;

    explicit Inputs(std::size_t count)
        : positions(count)
        , rotations(count) {
        std::mt19937 random{0x513a2U};
        std::uniform_real_distribution<float> offsets{-480000, 480000};
        std::normal_distribution<float> normal{0, 1};
        for (std::size_t index{}; index < count; ++index) {
            positions[index] = {
                262144 + offsets(random), -262144 + offsets(random), 1000000 + offsets(random)};
            auto const q{normalized(
                Quaternion4f{normal(random), normal(random), normal(random), normal(random)})};
            rotations[index] = {q.x(), q.y(), q.z(), q.w()};
            if (index % 11 == 0) {
                for (auto& component : rotations[index]) {
                    component *= index % 2 == 0 ? 1.00002f : 0.99998f;
                }
            }
        }
    }
    auto view() const -> TransformInput {
        return {std::as_bytes(std::span{positions}), std::as_bytes(std::span{rotations})};
    }
};

auto compare(Inputs const& inputs, PackingParameters const& parameters) -> void {
    auto const count{inputs.positions.size()};
    auto const view{inputs.view()};
    PackedTransform const sentinel{{-1234, 2345, -3456}, {0xabcdef01U}};
    std::vector<PackedTransform> const blank(count + 2, sentinel);
    auto expected_transforms{blank};
    auto expected_positions{blank};
    auto expected_rotations{blank};
    for (std::size_t index{}; index < count; ++index) {
        auto const& q{inputs.rotations[index]};
        auto const position{Vector3f{inputs.positions[index]}};
        auto const rotation{pack_normalized_quat32(q[0], q[1], q[2], q[3])};
        expected_transforms[index + 1] = {position, rotation};
        expected_positions[index + 1].position = position;
        expected_rotations[index + 1].rotation = rotation;
    }

    auto const check_transforms{[&](TransformPacker const& packer, TransformInput input) {
        auto output{blank};
        auto const bounds{packer.pack_transforms(input, std::span{output}.subspan(1, count))};
        EXPECT_EQ(std::memcmp(output.data(),
                              expected_transforms.data(),
                              output.size() * sizeof(PackedTransform)),
                  0);
        return bounds;
    }};
    auto const scalar_bounds{check_transforms(
        TransformPacker{parameters, BoundsMode::Calculate, PackingBackend::Scalar}, view)};
    auto const production_bounds{check_transforms(
        TransformPacker{parameters, BoundsMode::Calculate, PackingBackend::Production}, view)};
    EXPECT_EQ(scalar_bounds.empty(), count == 0);
    EXPECT_EQ(scalar_bounds.minimum, production_bounds.minimum);
    EXPECT_EQ(scalar_bounds.maximum, production_bounds.maximum);

    // Offset both byte streams independently to exercise unaligned reads.
    std::vector<std::byte> bytes(view.positions.size() + view.rotations.size() + 2);
    auto const position_bytes{std::span{bytes}.subspan(1, view.positions.size())};
    auto const rotation_bytes{
        std::span{bytes}.subspan(2 + view.positions.size(), view.rotations.size())};
    std::ranges::copy(view.positions, position_bytes.begin());
    std::ranges::copy(view.rotations, rotation_bytes.begin());

    for (auto const backend : {PackingBackend::Scalar, PackingBackend::Production}) {
        SCOPED_TRACE(static_cast<int>(backend));
        TransformPacker const packer{parameters, BoundsMode::Skip, backend};
        EXPECT_TRUE(check_transforms(packer, view).empty());
        EXPECT_TRUE(check_transforms(packer, {position_bytes, rotation_bytes}).empty());

        auto positions{blank};
        packer.pack_positions(view.positions, std::span{positions}.subspan(1, count));
        EXPECT_EQ(std::memcmp(positions.data(),
                              expected_positions.data(),
                              positions.size() * sizeof(PackedTransform)),
                  0);

        auto rotations{blank};
        packer.pack_rotations(view.rotations, std::span{rotations}.subspan(1, count));
        EXPECT_EQ(std::memcmp(rotations.data(),
                              expected_rotations.data(),
                              rotations.size() * sizeof(PackedTransform)),
                  0);
    }
}

TEST(SandboxISMCBatchPacking, RandomBatchesAndEveryTailMatchExactly) {
    PackingParameters const parameters{Vector3f{31, -57, 123}, Vector3f{100, 17, 300}};
    for (std::size_t count{}; count <= 48; ++count) {
        SCOPED_TRACE(count);
        compare(Inputs{count}, parameters);
    }
    for (auto const count : {256U, 4000U}) {
        SCOPED_TRACE(count);
        compare(Inputs{count}, parameters);
    }
}

TEST(SandboxISMCBatchPacking, WidePositionsAndQuaternionTiesAndSigns) {
    Inputs inputs{0};
    for (float const value : {-250000000.0f, -7.75f, 0.125f, 250000000.0f}) {
        for (auto largest{0U}; largest < 4; ++largest) {
            for (auto const sign : {-1.0f, 1.0f}) {
                inputs.positions.push_back({value, value, value});
                std::array<float, 4> rotation{};
                rotation[largest] = sign;
                inputs.rotations.push_back(rotation);
                inputs.positions.push_back({value, value, value});
                rotation = {0.5f * sign, -0.5f * sign, 0.5f * sign, -0.5f * sign};
                inputs.rotations.push_back(rotation);
                inputs.positions.push_back({value, value, value});
                rotation = {};
                rotation[largest] = quaternion_component_limit * sign;
                rotation[(largest + 1) % 4] = -quaternion_component_limit * sign;
                inputs.rotations.push_back(rotation);
            }
        }
    }
    compare(inputs, {{}, Vector3f{7, 3, 19}});
}

TEST(SandboxISMCBatchPacking, DirectBasisMatchesIndependentlyRotatedCorners) {
    Inputs inputs{1000};
    for (auto const origin : {Vector3f{0, 0, 0}, Vector3f{-71, 203, 19}}) {
        for (auto const extent : {Vector3f{0, 0, 0}, Vector3f{7, 23, 11}}) {
            PackingParameters const parameters{origin, extent};
            auto const count{inputs.positions.size()};
            for (std::size_t index{}; index < count; ++index) {
                auto rotation{inputs.rotations[index]};
                // Also exercise the accepted normalization tolerance.
                auto const scale{index % 2 == 0 ? 1.00002f : 0.99998f};
                for (auto& component : rotation) {
                    component *= scale;
                }
                auto const& position{inputs.positions[index]};
                PackedTransform packed{};
                TransformBounds bounds{};
                bounds = ismc::TransformPacker{parameters,
                                               ismc::BoundsMode::Calculate,
                                               ismc::PackingBackend::Scalar}
                             .pack_transforms({std::as_bytes(std::span{&position, 1}),
                                               std::as_bytes(std::span{&rotation, 1})},
                                              std::span{&packed, 1});
                std::array<double, 3> low{1e30, 1e30, 1e30};
                std::array<double, 3> high{-1e30, -1e30, -1e30};
                for (auto corner{0U}; corner < 8; ++corner) {
                    std::array<double, 3> v{};
                    std::array<double, 3> t{};
                    for (auto axis{0U}; axis < 3; ++axis) {
                        v[axis] = static_cast<double>(origin[axis]) +
                                  ((corner & (1U << axis)) != 0 ? 1.0 : -1.0) * extent[axis];
                    }
                    for (auto axis{0U}; axis < 3; ++axis) {
                        auto const j{(axis + 1) % 3};
                        auto const k{(axis + 2) % 3};
                        t[axis] = 2.0 * (rotation[j] * v[k] - rotation[k] * v[j]);
                    }
                    for (auto axis{0U}; axis < 3; ++axis) {
                        auto const j{(axis + 1) % 3};
                        auto const k{(axis + 2) % 3};
                        auto const result{position[axis] + v[axis] + rotation[3] * t[axis] +
                                          rotation[j] * t[k] - rotation[k] * t[j]};
                        low[axis] = std::min(low[axis], result);
                        high[axis] = std::max(high[axis], result);
                    }
                }
                for (auto axis{0U}; axis < 3; ++axis) {
                    // Four sequential float additions at world-coordinate magnitude.
                    auto const tolerance{4.0 * std::numeric_limits<float>::epsilon() *
                                         (std::abs(static_cast<double>(position[axis])) + 1000.0)};
                    EXPECT_NEAR(bounds.minimum[axis], low[axis], tolerance);
                    EXPECT_NEAR(bounds.maximum[axis], high[axis], tolerance);
                }
            }
        }
    }
}
}
