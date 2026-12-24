#include <ioj/constrained_numbers.h>
#include <ioj/enum_array.h>
#include <ioj/enum_traits.h>
#include <ioj/memory/virtual_address_reservation.h>
#include <ioj/memory/virtual_array.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/memory/virtual_regions.h>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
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
    static inline std::array<std::size_t, 2> destructions{};
};
}

template <>
constexpr auto ioj::enum_count<ArrayKey>() noexcept -> std::size_t {
    return 2;
}

namespace ioj::memory::tests {
using InitResult = VirtualAddressReservation::InitResult;

TEST(VirtualArrayTest, PreservesValuesAndAddressesAcrossPageBoundaries) {
    using Element = std::array<std::size_t, 3>;
    auto const page_bytes{page_size()};
    ASSERT_NE(page_bytes % sizeof(Element), 0u);

    VirtualAddressReservation reservation;
    ASSERT_EQ(reservation.initialise(3), InitResult::Success);
    auto regions{reservation.request_regions(Positive<VirtualRegions::PageCount>{3},
                                             Positive<std::uint32_t>{1})};
    auto region{regions.claim_next()};
    ASSERT_TRUE(region.ensure_committed(1));
    VirtualArray<Element> values{std::move(region)};
    EXPECT_EQ(values.capacity(), page_bytes / sizeof(Element));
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
    ASSERT_EQ(result.size(), 2 * page_bytes / sizeof(Element) + 1);
    std::size_t index{};
    for (auto const& element : result) {
        EXPECT_EQ(element, (Element{index, index + 1, index + 2}));
        ++index;
    }
    EXPECT_EQ(index, result.size());
}

TEST(VirtualArrayTest, ReservesAndTransfersNonTrivialElements) {
    VirtualAddressReservation reservation;
    ASSERT_EQ(reservation.initialise(2), InitResult::Success);
    auto regions{reservation.request_regions(Positive<VirtualRegions::PageCount>{2},
                                             Positive<std::uint32_t>{1})};
    TrackedElement::constructions = 0;
    TrackedElement::destructions = {};
    {
        VirtualArray<TrackedElement> values{regions.claim_next()};
        values.reserve(0);
        EXPECT_EQ(values.capacity(), 0u);
        EXPECT_EQ(values.begin(), values.end());

        auto const per_page{page_size() / sizeof(TrackedElement)};
        values.reserve(per_page);
        EXPECT_EQ(values.capacity(), per_page);
        EXPECT_EQ(TrackedElement::constructions, 0u);

        auto& first{values.emplace_back(0u)};
        values.reserve(per_page + 1);
        EXPECT_EQ(values.capacity(), values.max_size());
        EXPECT_EQ(TrackedElement::constructions, 1u);
        auto& second{values.emplace_back(1u)};

        auto const moved{std::move(values)};
        EXPECT_TRUE(values.empty());
        EXPECT_EQ(values.begin(), values.end());
        EXPECT_EQ(values.data(), nullptr);
        EXPECT_EQ(values.max_size(), 0u);
        ASSERT_EQ(moved.size(), 2u);
        EXPECT_EQ(&moved[0], &first);
        EXPECT_EQ(&moved.at(1), &second);
        EXPECT_EQ(TrackedElement::constructions, 2u);
        EXPECT_EQ(TrackedElement::destructions[0], 0u);
        EXPECT_EQ(TrackedElement::destructions[1], 0u);
    }
    EXPECT_EQ(TrackedElement::destructions[0], 1u);
    EXPECT_EQ(TrackedElement::destructions[1], 1u);
}

TEST(VirtualArrayTest, ConstructsIndependentArraysThroughEnumFactory) {
    VirtualAddressReservation reservation;
    ASSERT_EQ(reservation.initialise(2), InitResult::Success);
    auto regions{reservation.request_regions(Positive<VirtualRegions::PageCount>{1},
                                             Positive<std::uint32_t>{2})};
    auto arrays{
        make_enum_array<ArrayKey>([&regions] { return VirtualArray<int>{regions.claim_next()}; })};

    auto& first{arrays[ArrayKey::First]};
    auto& second{arrays[ArrayKey::Second]};
    first.push_back(11);
    first.push_back(12);
    EXPECT_EQ(second.capacity(), 0u);
    second.push_back(21);

    EXPECT_NE(first.data(), second.data());
    ASSERT_EQ(first.size(), 2u);
    ASSERT_EQ(second.size(), 1u);
    EXPECT_EQ(first[0], 11);
    EXPECT_EQ(first[1], 12);
    EXPECT_EQ(second[0], 21);
}
}
