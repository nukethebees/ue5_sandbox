#include <ioj/index_span.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>

namespace ioj::tests {
namespace {
constexpr std::size_t maximum{std::numeric_limits<std::uint32_t>::max()};

constexpr auto empty_at(std::size_t const position) -> bool {
    auto const span{IndexSpan::from_half_open(position, position)};
    return span.is_empty() && span.start() == position && span.end() == position;
}

static_assert(empty_at(0));
static_assert(empty_at(7));
static_assert(empty_at(maximum));

constexpr auto interval{IndexSpan::from_half_open(3, 9)};
static_assert(interval == IndexSpan{3, 6});
static_assert(!interval.is_empty() && interval.start() == 3 && interval.end() == 9);
static_assert(IndexSpan::from_closed(3, 8) == interval);

constexpr auto singleton{IndexSpan::from_closed(7, 7)};
static_assert(singleton.start() == 7 && singleton.count == 1 && singleton.end() == 8);

constexpr auto full{IndexSpan::from_half_open(0, maximum)};
static_assert(full.count == maximum && full.end() == maximum);
constexpr auto last{IndexSpan::from_closed(maximum - 1, maximum - 1)};
static_assert(last.count == 1 && last.end() == maximum);

#ifndef NDEBUG
TEST(IndexSpan, RejectsReversedEndpoints) {
    EXPECT_DEATH(static_cast<void>(IndexSpan::from_half_open(9, 3)), "");
    EXPECT_DEATH(static_cast<void>(IndexSpan::from_closed(9, 3)), "");
}

TEST(IndexSpan, RejectsUnrepresentableExclusiveEnds) {
    EXPECT_DEATH(static_cast<void>(IndexSpan::from_closed(maximum, maximum)), "");
    EXPECT_DEATH(
        static_cast<void>(IndexSpan::from_closed(0, std::numeric_limits<std::size_t>::max())), "");
    if constexpr (std::numeric_limits<std::size_t>::max() > maximum) {
        EXPECT_DEATH(static_cast<void>(IndexSpan::from_half_open(0, maximum + 1)), "");
    }
}
#endif
}
} // namespace ioj::tests
