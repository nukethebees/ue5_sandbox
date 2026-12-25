#include <ioj/constrained_numbers.h>
#include <ioj/enum_array.h>
#include <ioj/enum_traits.h>
#include <ioj/memory/virtual_array.h>
#include <ioj/memory/virtual_region.h>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace {
enum class ArrayKey : std::uint8_t {
    First,
    Second,
};

struct TrackedElement {
    explicit TrackedElement(std::size_t const id)
        : index{id} {
        ++constructions;
    }
    ~TrackedElement() { ++destructions[index]; }

    TrackedElement(TrackedElement const&) = delete;
    TrackedElement(TrackedElement&&) = delete;
    auto operator=(TrackedElement const&) -> TrackedElement& = delete;
    auto operator=(TrackedElement&&) -> TrackedElement& = delete;

    std::size_t index;
    static inline std::size_t constructions{};
    static inline std::array<std::size_t, 4> destructions{};
};
}

template <>
constexpr auto ioj::enum_count<ArrayKey>() noexcept -> std::size_t {
    return 2;
}

namespace ioj::memory::tests {
TEST(VirtualArrayTest, PreservesValuesAndAddressesAcrossPageBoundaries) {
    using Element = std::array<std::size_t, 3>;
    auto const page_bytes{page_size()};
    ASSERT_NE(page_bytes % sizeof(Element), 0u);

    auto const requested{2 * page_bytes / sizeof(Element) + 1};
    VirtualArray<Element> values{Positive<std::size_t>::make(requested)};
    EXPECT_EQ(values.data(), nullptr);
    EXPECT_EQ(values.capacity(), 0u);
    EXPECT_EQ(values.max_size(), 3 * page_bytes / sizeof(Element));

    Element const initial{0, 1, 2};
    values.push_back(initial);
    auto* const first{&values[0]};
    for (std::size_t pages{1}; pages < 3; ++pages) {
        auto const limit{pages * page_bytes / sizeof(Element)};
        for (auto index{values.size()}; index < limit; ++index) {
            values.push_back(Element{index, index + 1, index + 2});
        }
        EXPECT_EQ(values.capacity(), limit);

        auto* const previous{&values[limit - 1]};
        values.push_back(Element{limit, limit + 1, limit + 2});
        EXPECT_EQ(values.capacity(), (pages + 1) * page_bytes / sizeof(Element));
        EXPECT_EQ(&values.at(limit - 1), previous);
        EXPECT_EQ(values.data(), first);
    }

    auto const& result{values};
    ASSERT_EQ(result.size(), requested);
    std::size_t index{};
    for (auto const& element : result) {
        EXPECT_EQ(element, (Element{index, index + 1, index + 2}));
        ++index;
    }
    EXPECT_EQ(index, result.size());
}

TEST(VirtualArrayTest, ReservesAndTransfersNonTrivialElements) {
    auto const per_page{page_size() / sizeof(TrackedElement)};
    TrackedElement::constructions = 0;
    TrackedElement::destructions = {};
    {
        VirtualArray<TrackedElement> values{Positive<std::size_t>::make(per_page + 1)};
        values.reserve(0);
        EXPECT_EQ(values.data(), nullptr);
        EXPECT_EQ(values.capacity(), 0u);
        EXPECT_EQ(values.begin(), values.end());

        values.reserve(per_page);
        EXPECT_TRUE(values.empty());
        EXPECT_EQ(values.capacity(), per_page);
        EXPECT_EQ(TrackedElement::constructions, 0u);

        auto& first{values.emplace_back(0u)};
        values.reserve(per_page + 1);
        EXPECT_EQ(values.size(), 1u);
        EXPECT_EQ(values.capacity(), values.max_size());
        EXPECT_EQ(TrackedElement::constructions, 1u);
        auto& second{values.emplace_back(1u)};

        auto moved{std::move(values)};
        EXPECT_TRUE(values.empty());
        EXPECT_EQ(values.begin(), values.end());
        EXPECT_EQ(values.data(), nullptr);
        EXPECT_EQ(values.max_size(), 2 * per_page);
        ASSERT_EQ(moved.size(), 2u);
        EXPECT_EQ(&moved[0], &first);
        EXPECT_EQ(&moved.at(1), &second);

        VirtualArray<TrackedElement> destination;
        destination.emplace_back(2u);
        destination = std::move(moved);
        EXPECT_EQ(TrackedElement::destructions[2], 1u);
        EXPECT_TRUE(moved.empty());
        EXPECT_EQ(moved.data(), nullptr);
        EXPECT_EQ(moved.max_size(), 2 * per_page);
        moved.emplace_back(3u);

        auto& alias{destination};
        destination = std::move(alias);
        ASSERT_EQ(destination.size(), 2u);
        EXPECT_EQ(destination.max_size(), 2 * per_page);
        EXPECT_EQ(&destination[0], &first);
        EXPECT_EQ(&destination[1], &second);
        EXPECT_EQ(TrackedElement::constructions, 4u);
        EXPECT_EQ(TrackedElement::destructions[0], 0u);
        EXPECT_EQ(TrackedElement::destructions[1], 0u);
    }
    for (auto const count : TrackedElement::destructions) {
        EXPECT_EQ(count, 1u);
    }
}

TEST(VirtualArrayTest, DefaultConstructsIndependentEnumArrays) {
    EnumArray<VirtualArray<float>, ArrayKey> arrays;
    auto& first{arrays[ArrayKey::First]};
    auto& second{arrays[ArrayKey::Second]};
    EXPECT_EQ(first.data(), nullptr);
    first.push_back(11.0f);
    first.push_back(12.0f);
    EXPECT_EQ(second.data(), nullptr);
    EXPECT_EQ(second.capacity(), 0u);
    second.push_back(21.0f);

    EXPECT_NE(first.data(), second.data());
    ASSERT_EQ(first.size(), 2u);
    ASSERT_EQ(second.size(), 1u);
    EXPECT_EQ(first[0], 11.0f);
    EXPECT_EQ(first[1], 12.0f);
    EXPECT_EQ(second[0], 21.0f);
}

TEST(VirtualArrayDeathTest, RejectsUnrepresentableCapacity) {
    auto const byte_overflow{std::numeric_limits<std::size_t>::max() / sizeof(float) + 2};
    EXPECT_DEATH(VirtualArray<float>{Positive<std::size_t>::make(byte_overflow)},
                 "VirtualArray byte count overflows");

    auto const max_pages{std::numeric_limits<VirtualRegion::PageCount>::max()};
    auto const page_overflow{max_pages * page_size() + 1};
    EXPECT_DEATH(VirtualArray<std::byte>{Positive<std::size_t>::make(page_overflow)},
                 "VirtualArray page count overflows");
}
}
