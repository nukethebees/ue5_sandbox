#include <ioj/loop_bounds.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <vector>

namespace {
void expect_sequence(std::int32_t const begin, std::int32_t const end, std::int32_t const offset) {
    std::vector<std::int32_t> actual;
    for (auto const bound : ioj::make_rotated_loop_bounds(begin, end, offset)) {
        for (auto i{bound.begin}; i < bound.end; ++i) {
            actual.push_back(i);
        }
    }

    std::vector<std::int32_t> expected;
    auto const count{end - begin};
    if (count > 0) {
        auto const normalized_offset{offset % count};
        for (std::int32_t i{}; i < count; ++i) {
            expected.push_back(begin + ((i + normalized_offset) % count));
        }
    }
    EXPECT_EQ(actual, expected);
}
}

TEST(NativeCoreLoopBounds, MatchesModuloReference) {
    for (std::int32_t offset{}; offset < 24; ++offset) {
        expect_sequence(10, 20, offset);
    }
    for (std::int32_t offset{}; offset < 16; ++offset) {
        expect_sequence(0, 10, offset);
        expect_sequence(5, 13, offset);
    }
    expect_sequence(100, 300, std::numeric_limits<std::int32_t>::max());
    expect_sequence(42, 43, std::numeric_limits<std::int32_t>::max());
    expect_sequence(7, 7, 999);
}
