#include <ioj/quaternion.h>
#include <ioj/rotator_types.h>
#include <ioj/testing/test_case.h>
#include <ioj/vector.h>
#include <ioj/vector_value_math.h>

#include <gtest/gtest.h>

#include <format>
#include <limits>
#include <string>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-snake-case"
#endif

namespace numeric_conversion_test {
template <auto Count, typename T = float>
struct IndexedSource {
    constexpr auto operator[](int const index) const -> T {
        return static_cast<T>(index) + T{0.25};
    }

    static constexpr auto NumComponents{Count};
};
struct ReferenceSource {
    constexpr auto operator[](std::size_t const index) const -> float const& {
        return values[index];
    }

    static constexpr unsigned NumComponents{3};
    float values[3]{1.f, 2.f, 3.f};
};
struct RuntimeCount {
    auto operator[](int) const -> double;

    static int NumComponents;
};
struct NonIntegralCount {
    auto operator[](int) const -> double;

    static constexpr double NumComponents{3.0};
};
struct MutableOnlySource {
    auto operator[](int) -> double;

    static constexpr int NumComponents{3};
};
struct NonNumericSource {
    auto operator[](int) const -> void*;

    static constexpr int NumComponents{3};
};
struct Fields {
    double x{1.25};
    double y{2.5};
    double z{3.75};
    double w{4.5};
};
struct UpperFields {
    double X{1.25};
    double Y{2.5};
    double Z{3.75};
    double W{4.5};
};
struct Accessors {
    constexpr auto x() const { return 1.25; }
    constexpr auto y() const { return 2.5; }
    constexpr auto z() const { return 3.75; }
    constexpr auto w() const { return 4.5; }
};
struct UpperAccessors {
    constexpr auto X() const { return 1.25; }
    constexpr auto Y() const { return 2.5; }
    constexpr auto Z() const { return 3.75; }
    constexpr auto W() const { return 4.5; }
};
struct EulerFields {
    double pitch{1.25};
    double yaw{2.5};
    double roll{3.75};
};
struct UpperEulerFields {
    double Pitch{1.25};
    double Yaw{2.5};
    double Roll{3.75};
};
struct EulerAccessors {
    constexpr auto pitch() const { return 1.25; }
    constexpr auto yaw() const { return 2.5; }
    constexpr auto roll() const { return 3.75; }
};
struct UpperEulerAccessors {
    constexpr auto Pitch() const { return 1.25; }
    constexpr auto Yaw() const { return 2.5; }
    constexpr auto Roll() const { return 3.75; }
};
}

TEST(IojCoreVector, ExplicitStructuralConversionsPreserveComponentsAndDefaults) {
    using namespace ioj;
    using namespace numeric_conversion_test;
    auto const check{[]<typename Source>(Source const source) {
        static_assert(!std::is_convertible_v<Source, Quaternion4f>);
        EXPECT_EQ(Quaternion4f{source}, (Quaternion4f{1.25f, 2.5f, 3.75f, 4.5f}));
    }};
    check(Fields{});
    check(UpperFields{});
    check(Accessors{});
    check(UpperAccessors{});
    EXPECT_EQ(Vector3f{}, (Vector3f{0.f, 0.f, 0.f}));
    EXPECT_EQ(Quaternion4f{}, (Quaternion4f{0.f, 0.f, 0.f, 1.f}));
    static_assert(!std::is_constructible_v<Vector3f, Vector2f>);
    static_assert(std::is_trivially_copyable_v<Quaternion4f>);
    static_assert(sizeof(Quaternion4f) == 16 && alignof(Quaternion4f) == 16);
    static_assert(Quaternion4f{UpperFields{}}.z() == 3.75f);
}

TEST(IojCoreVector, IndexedConversionsPreserveDimensionsAndDeduceScalarTypes) {
    using namespace ioj;
    using namespace numeric_conversion_test;
    auto const check{[]<int N, typename T = float>() {
        constexpr IndexedSource<N, T> source;
        constexpr Vector<float, N> converted{source};
        constexpr Vector deduced{source};
        static_assert(std::same_as<std::remove_cv_t<decltype(deduced)>, Vector<T, N>>);
        static_assert(!std::is_convertible_v<IndexedSource<N, T>, Vector<float, N>>);
        static_assert(converted[N - 1] == N - 0.75f);
        auto const count{converted.elements.size()};
        for (std::size_t i{}; i < count; ++i) {
            EXPECT_EQ(converted[i], deduced[i]) << "component " << i;
            EXPECT_EQ(converted[i], static_cast<float>(i) + 0.25f);
        }
    }};
    check.operator()<1, double>();
    check.operator()<2>();
    check.operator()<3>();
    check.operator()<4>();
    check.operator()<7, double>();

    constexpr Vector from_reference{ReferenceSource{}};
    static_assert(std::same_as<std::remove_cv_t<decltype(from_reference)>, Vector3f>);
    EXPECT_EQ(from_reference, (Vector3f{1.f, 2.f, 3.f}));
    EXPECT_EQ(Vector{from_reference}, from_reference);
    EXPECT_EQ((Vector{std::array{1.f, 2.f, 3.f}}), from_reference);

    static_assert(!std::is_constructible_v<Vector3f, Vector2f>);
    static_assert(!std::is_constructible_v<Vector2f, Vector3f>);
    static_assert(!std::is_constructible_v<Vector3f, Fields>);
    static_assert(!std::is_constructible_v<Vector3f, NonNumericSource>);
    static_assert(!IndexedComponents<RuntimeCount>);
    static_assert(!IndexedComponents<NonIntegralCount>);
    static_assert(!IndexedComponents<MutableOnlySource>);
    static_assert(!IndexedComponents<IndexedSource<0>>);
    static_assert(!IndexedComponents<IndexedSource<-1>>);
}

TEST(IojCoreVector, ExplicitEulerConversionsDelegateToComponentConstruction) {
    using namespace ioj;
    using namespace numeric_conversion_test;
    auto const check{[]<typename Source>(Source const source) {
        static_assert(!std::is_convertible_v<Source, Rotator3f>);
        EXPECT_EQ(Rotator3f{source}, (Rotator3f{1.25f, 2.5f, 3.75f}));
    }};
    check(EulerFields{});
    check(UpperEulerFields{});
    check(numeric_conversion_test::EulerAccessors{});
    check(UpperEulerAccessors{});
    check(Rotator3d{1.25, 2.5, 3.75});
    EXPECT_EQ(Rotator3f{}, (Rotator3f{0, 0, 0}));
    static_assert(std::is_trivially_copyable_v<Rotator3f>);
    static_assert(sizeof(Rotator3f) == 3 * sizeof(float));
    static_assert(Rotator3f{UpperEulerFields{}}.yaw == 2.5f);
}

template <typename T>
concept HasZComponent = requires(T value) { value.z(); };
template <typename T>
concept HasWComponent = requires(T value) { value.w(); };
static_assert(!HasZComponent<ioj::Vector<float, 2>>);
static_assert(HasZComponent<ioj::Vector<float, 3>>);
static_assert(!HasWComponent<ioj::Vector<float, 3>>);
static_assert(HasWComponent<ioj::Vector<float, 4>>);
static_assert(std::is_trivially_copyable_v<ioj::Vector3f>);
static_assert(sizeof(ioj::Vector3f) == sizeof(float) * 3);
static_assert(ioj::Vector<int, 3>{1, 2, 3} < ioj::Vector<int, 3>{1, 2, 4});
static_assert(std::same_as<decltype(std::declval<ioj::Vector3f&>().x()), float&>);
static_assert(std::same_as<decltype(std::declval<ioj::Vector3f const&>().x()), float const&>);

TEST(IojCoreVector, MovesTowardsTargetWithoutOvershoot) {
    auto const current{ioj::Vector3f{3.0, 4.0, 0.0}};
    auto const target{ioj::Vector3f{0.0, 0.0, 0.0}};

    auto const stepped{ioj::move_towards(current, target, 2.0)};
    EXPECT_NEAR(stepped.x(), 1.8, 1.e-6);
    EXPECT_NEAR(stepped.y(), 2.4, 1.e-6);
    EXPECT_DOUBLE_EQ(stepped.z(), 0.0);
    EXPECT_EQ(ioj::move_towards(current, target, 5.0), target);
    EXPECT_EQ(ioj::move_towards(current, target, 6.0), target);
    EXPECT_EQ(ioj::move_towards(current, target, 0.0), current);
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct VectorValidity {
    bool finite;
    bool positive_finite;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
using VectorDimensionsCase = ioj::testing::TestCase<ioj::Vector3f, VectorValidity>;
using VectorDimensions = testing::TestWithParam<VectorDimensionsCase>;

TEST_P(VectorDimensions, ChecksFinitePositiveDimensions) {
    auto const& test{GetParam()};
    EXPECT_EQ(ioj::is_finite(test.input), test.expected.finite);
    EXPECT_EQ(ioj::is_positive_finite(test.input), test.expected.positive_finite);
}

constexpr VectorDimensionsCase dimension_cases[]{
    {"NegativeAndZero", {-1, 0, 3}, {true, false}},
    {"Positive", {1, 2, 3}, {true, true}},
    {"Zero", {0, 2, 3}, {true, false}},
    {"Negative", {1, -2, 3}, {true, false}},
    {"PositiveInfinity", {std::numeric_limits<double>::infinity(), 2, 3}, {false, false}},
    {"NotANumber", {1, std::numeric_limits<double>::quiet_NaN(), 3}, {false, false}},
    {"NegativeInfinity", {1, 2, -std::numeric_limits<double>::infinity()}, {false, false}}};
INSTANTIATE_TEST_SUITE_P(IojCoreVector,
                         VectorDimensions,
                         testing::ValuesIn(dimension_cases),
                         [](auto const& info) { return std::string{info.param.name}; });

TEST(IojCoreVector, NaNComparisonIsUnordered) {
    auto const nan{std::numeric_limits<double>::quiet_NaN()};
    ioj::Vector3f const unordered{nan, 0.0, 0.0};
    EXPECT_EQ(unordered <=> unordered, std::partial_ordering::unordered);
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

TEST(IojCoreVector, FormatsComponentsInOrder) {
    EXPECT_EQ(std::format("{}", ioj::Vector<int, 1>{42}), "(42)");
    EXPECT_EQ(std::format("{}", ioj::Vector<int, 3>{1, -2, 3}), "(1, -2, 3)");
    EXPECT_EQ(std::format("{:.2f}", ioj::Vector2f{1.5f, 2.f}), "(1.50, 2.00)");
    EXPECT_EQ(std::format("{}", ioj::Vector<int, 5>{1, 2, 3, 4, 5}), "(1, 2, 3, 4, 5)");
}
