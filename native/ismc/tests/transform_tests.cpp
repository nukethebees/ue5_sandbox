#include "ioj/ismc/packing.h"

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <numbers>
#include <random>

namespace ioj::ismc {
namespace {
auto angular_error(Quaternion4f original, Quaternion4f decoded) -> double {
    // Double precision avoids acos amplification of float dot-product rounding.
    auto const precise_dot{[](Quaternion4f left, Quaternion4f right) {
        return static_cast<double>(left.x()) * right.x() +
               static_cast<double>(left.y()) * right.y() +
               static_cast<double>(left.z()) * right.z() +
               static_cast<double>(left.w()) * right.w();
    }};
    auto const cosine{precise_dot(original, decoded) /
                      std::sqrt(precise_dot(original, original) * precise_dot(decoded, decoded))};
    return 2.0 * std::acos(std::clamp(std::abs(cosine), 0.0, 1.0)) * 180.0 / std::numbers::pi;
}

TEST(SandboxISMCPacking, GoldenQuaternionsAndSignEquivalence) {
    EXPECT_EQ(Quaternion4f{}, (Quaternion4f{0, 0, 0, 1}));
    EXPECT_EQ(pack_normalized_quat32(Quaternion4f{}).bits, 0x80200803U);
    for (auto index{0U}; index < 4; ++index) {
        auto quaternion{Quaternion4f{0, 0, 0, 0}};
        quaternion[index] = 1.0f;
        auto const packed{pack_normalized_quat32(quaternion)};
        EXPECT_EQ(packed.bits, 0x80200800U | index);
        EXPECT_EQ(pack_normalized_quat32(quaternion * -1.0f).bits, packed.bits);
        EXPECT_LT(angular_error(quaternion, unpack_quat32(packed)), 0.15);
    }
    auto const boundary{pack_normalized_quat32(
        Quaternion4f{quaternion_component_limit, -quaternion_component_limit, 0, 0})};
    EXPECT_EQ(boundary.bits, 0x80200000U);
    EXPECT_EQ(pack_normalized_quat32(Quaternion4f{0.5f, 0.5f, 0.5f, 0.5f}).bits, 0xda769da4U);
}

TEST(SandboxISMCPacking, AxesNearHalfTurns) {
    for (auto axis{0U}; axis < 3; ++axis) {
        for (auto const angle : {0.0f, 0.001f, 1.0f, 1.5707963f, 3.14158f, 3.1415927f, 3.14160f}) {
            auto quaternion{Quaternion4f{0, 0, 0, std::cos(angle * 0.5f)}};
            quaternion[axis] = std::sin(angle * 0.5f);
            auto const packed{pack_normalized_quat32(quaternion)};
            EXPECT_LT(angular_error(quaternion, unpack_quat32(packed)), 0.3);
        }
    }
}

TEST(SandboxISMCPacking, RandomQuaternionRoundTrips) {
    std::mt19937 random{0x513a2U};
    std::normal_distribution<float> normal{0.0f, 1.0f};
    double maximum{};
    constexpr auto count{2048};
    for (auto index{0}; index < count; ++index) {
        auto const quaternion{normalized(
            Quaternion4f{normal(random), normal(random), normal(random), normal(random)})};
        auto const packed{pack_normalized_quat32(quaternion)};
        EXPECT_EQ(pack_normalized_quat32((quaternion * -1.0f)).bits, packed.bits);
        auto const error{angular_error(quaternion, unpack_quat32(packed))};
        maximum = std::max(maximum, error);
    }
    EXPECT_LT(maximum, 0.3);
    EXPECT_LT(2.0 * std::sin(maximum * std::numbers::pi / 360.0), rotation_error_chord);
}

TEST(SandboxISMCPacking, ScalarBoundsUseSourceGeometry) {
    std::array const positions{std::array{17.0f, -25.0f, 31.0f}, std::array{-1.0f, 5.0f, 9.0f}};
    std::array const rotations{std::array{0.0f, 0.0f, 0.0f, 1.0f},
                               std::array{0.0f, 0.0f, 0.0f, -1.0f}};
    std::array<PackedTransform, 2> output{};
    PackingParameters const parameters{Vector3f{2, -3, 4}, Vector3f{5, 6, 7}};
    TransformBounds bounds{};
    TransformPacker const packer{parameters, BoundsMode::Calculate, PackingBackend::Scalar};
    bounds = packer.pack_transforms(
        {std::as_bytes(std::span{positions}), std::as_bytes(std::span{rotations})}, output);
    EXPECT_FALSE(bounds.empty());
    EXPECT_EQ(bounds.minimum, (Vector3f{-4, -34, 6}));
    EXPECT_EQ(bounds.maximum, (Vector3f{24, 8, 42}));
    for (auto const& packed : output) {
        EXPECT_EQ(packed.rotation.bits, 0x80200803U);
    }
    EXPECT_EQ(output[0].position, (Vector3f{17, -25, 31}));
    bounds = packer.pack_transforms({}, {});
    EXPECT_TRUE(bounds.empty());
}

TEST(SandboxISMCPacking, NormalizedEncoderContractAndComponentEdges) {
    EXPECT_TRUE(is_normalized_quaternion(Quaternion4f{0, 0, 0, 1}));
    EXPECT_FALSE(is_normalized_quaternion(Quaternion4f{0, 0, 0, 0}));
    EXPECT_FALSE(is_normalized_quaternion(Quaternion4f{0, 0, 0, 1.001f}));
    EXPECT_FALSE(
        is_normalized_quaternion(Quaternion4f{0, 0, 0, std::numeric_limits<float>::quiet_NaN()}));
    EXPECT_FALSE(
        is_normalized_quaternion(Quaternion4f{0, 0, 0, std::numeric_limits<float>::infinity()}));
    for (auto const direction : {-1.0f, 0.0f, 1.0f}) {
        EXPECT_EQ(
            quantize_quaternion_component(std::nextafter(-quaternion_component_limit, direction)),
            0U);
        EXPECT_EQ(
            quantize_quaternion_component(std::nextafter(quaternion_component_limit, direction)),
            1023U);
    }
}

TEST(SandboxISMCPacking, LittleEndianGpuWords) {
    PackedTransform packed{};
    packed.position = {-1.0f, 2.0f, 0.5f};
    packed.rotation.bits = 0x80200803;
    auto const words{std::bit_cast<std::array<std::uint32_t, 4>>(packed)};
    EXPECT_EQ(words,
              (std::array<std::uint32_t, 4>{0xbf800000, 0x40000000, 0x3f000000, 0x80200803}));
}
}
}
