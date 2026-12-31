#include <ioj/linear_map.h>
#include <ioj/linear_set.h>
#include <ioj/memory/scratch_memory.h>

#include <gtest/gtest.h>

#include <array>
#include <concepts>
#include <memory>
#include <utility>

namespace {
struct LinearKey {
    auto operator==(LinearKey const&) const -> bool = default;

    int id;
};
}

TEST(LinearSet, ClearsMembershipForReuse) {
    ioj::memory::ScratchMemory scratch{0};
    ioj::LinearSet<LinearKey> set{&scratch.coordinator()};
    set.reserve(2);

    LinearKey const first{7};
    LinearKey const second{2};

    EXPECT_FALSE(set.contains(first));
    EXPECT_TRUE(set.insert(first));
    EXPECT_FALSE(set.insert(first));
    EXPECT_FALSE(set.contains(second));
    set.unchecked_insert(second);
    EXPECT_TRUE(set.contains(first));
    EXPECT_TRUE(set.contains(second));

    set.clear();
    EXPECT_FALSE(set.contains(first));
    EXPECT_FALSE(set.contains(second));
    EXPECT_TRUE(set.insert(first));
    EXPECT_TRUE(set.contains(first));
}

TEST(LinearMap, PreservesAssociationsAcrossGrowthAndRejectsReplacement) {
    ioj::memory::ScratchMemory scratch{0};
    ioj::LinearMap<LinearKey, int> map{&scratch.coordinator()};
    auto const& view{map};
    static_assert(std::same_as<decltype(view.find(LinearKey{0})), int const*>);
    static_assert(std::same_as<decltype(view.at(LinearKey{0})), int const&>);

    EXPECT_EQ(map.find(LinearKey{0}), nullptr);
    constexpr std::array ids{7, 2, 9, 1, 5, 8, 4, 6, 3};
    map.reserve(ids.size());
    for (auto const id : ids) {
        map.unchecked_insert(LinearKey{id}, id * 10);
    }

    map.reserve(ids.size() + 1);
    EXPECT_EQ(view.find(LinearKey{0}), nullptr);
    EXPECT_FALSE(map.insert(LinearKey{5}, 999));
    for (auto const id : ids) {
        EXPECT_EQ(view.at(LinearKey{id}), id * 10);
    }

    auto* const first{map.find(LinearKey{7})};
    ASSERT_NE(first, nullptr);
    *first = 71;
    map.at(LinearKey{2}) = 22;

    EXPECT_EQ(view.at(LinearKey{7}), 71);
    auto const* const second{view.find(LinearKey{2})};
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(*second, 22);
}

TEST(LinearMap, MovesOnlyOnSuccessfulInsertion) {
    ioj::memory::ScratchMemory scratch{0};
    ioj::LinearMap<int, std::unique_ptr<int>> map{&scratch.coordinator()};
    map.reserve(2);

    auto value{std::make_unique<int>(7)};
    ASSERT_TRUE(map.insert(1, std::move(value)));
    EXPECT_EQ(value, nullptr);

    auto replacement{std::make_unique<int>(9)};
    EXPECT_FALSE(map.insert(1, std::move(replacement)));
    ASSERT_NE(replacement, nullptr);
    EXPECT_EQ(*replacement, 9);
    EXPECT_EQ(*map.at(1), 7);
}

TEST(LinearMapDeathTest, RequiresExistingKeyForAt) {
    ioj::memory::ScratchMemory scratch{0};
    ioj::LinearMap<LinearKey, int> map{&scratch.coordinator()};
    EXPECT_DEATH(map.at(LinearKey{1}), "LinearMap key not found");
}
