#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/constrained_value.h>
#include <ioj/constrained_vectors.h>
#include <ioj/vector.h>

#include <gtest/gtest.h>

#include <concepts>
#include <cstddef>
#include <limits>
#include <type_traits>
#include <utility>

namespace ioj::tests {
static_assert(
    std::is_same_v<decltype(std::declval<FiniteVector<float, 3> const&>().get()), Vector3f>);
static_assert(sizeof(FiniteVector<float, 3>) == sizeof(Vector3f));
static_assert(FiniteVector<float, 3>{Vector3f{1, 2, 3}}.get() == Vector3f{1, 2, 3});
static_assert(std::constructible_from<Vector<float, 3>, Vector<double, 3>>);
static_assert(!std::constructible_from<FiniteVector<float, 3>, Vector<double, 3>>);
static_assert(NonNegativeFinite<double>{0}.get() == 0);
static_assert(!std::default_initializable<Positive<int>>);
static_assert(!std::default_initializable<NonEmptyString>);
static_assert(!noexcept(std::declval<NonEmptyString const&>().get()));

namespace constrained_value_forwarding {
inline constexpr auto is_positive = [](int const value) constexpr noexcept { return value > 0; };
inline constexpr auto short_result_policy{ConstrainedValuePolicy{
    is_positive, "Value must be positive", [](std::nullptr_t) constexpr noexcept {
        return short{1};
    }}};
inline constexpr auto permissive_policy{ConstrainedValuePolicy{
    is_positive, "Value must be positive", [](auto&&) constexpr noexcept { return 42; }}};

using ShortResult = ConstrainedValue<int, short_result_policy>;
using Permissive = ConstrainedValue<int, permissive_policy>;

static_assert(!std::constructible_from<ShortResult, std::nullptr_t>);
static_assert(Permissive{nullptr}.get() == 42);
static_assert(Permissive{7}.get() == 7);

TEST(ConstrainedValue, ForwardingPreservesCopyAndMoveConstruction) {
    auto original{Permissive::make(7)};
    Permissive copy{original};
    EXPECT_EQ(copy.get(), 7);

    Permissive const moved{std::move(copy)};
    EXPECT_EQ(moved.get(), 7);
}
}

TEST(ConstrainedValue, OwnsNonEmptyStringsAndSupportsFormatting) {
    EXPECT_FALSE(NonEmptyString::try_make(""));
    std::string source(100, 'x');
    auto const value{NonEmptyString::make(source)};
    source.clear();
    EXPECT_EQ(value.ref(), std::string(100, 'x'));
    EXPECT_EQ(std::format("{}", value), value.ref());
}

TEST(ConstrainedValue, RejectsNonFiniteVectorComponents) {
    using FinitePosition = FiniteVector<float, 3>;
    for (auto const invalid : {std::numeric_limits<float>::infinity(),
                               -std::numeric_limits<float>::infinity(),
                               std::numeric_limits<float>::quiet_NaN()}) {
        for (std::size_t component{}; component < 3; ++component) {
            Vector3f value{1, 2, 3};
            value[component] = invalid;
            EXPECT_FALSE(FinitePosition::try_make(value));
        }
    }
    EXPECT_TRUE(FinitePosition::try_make(
        {std::numeric_limits<float>::lowest(), 0, std::numeric_limits<float>::max()}));
}

TEST(ConstrainedValue, PreservesNumericPoliciesAndFormatting) {
    EXPECT_FALSE(NonNegativeFinite<double>::try_make(-1));
    EXPECT_FALSE(NonNegativeFinite<double>::try_make(std::numeric_limits<double>::infinity()));
    EXPECT_FALSE(NonNegative<double>::try_make(std::numeric_limits<double>::quiet_NaN()));
    EXPECT_TRUE(NonNegative<double>::try_make(std::numeric_limits<double>::infinity()));
    EXPECT_FALSE(Positive<int>::try_make(0));
    EXPECT_TRUE(NonNegative<int>::try_make(0));
    EXPECT_EQ(std::format("{}", Positive<int>::make(7)), "7");
}
}
