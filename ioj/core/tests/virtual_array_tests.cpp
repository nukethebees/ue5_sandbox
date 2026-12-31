#include <ioj/constrained_numbers.h>
#include <ioj/enum_array.h>
#include <ioj/enum_traits.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/virtual_array.h>

#include <gtest/gtest.h>

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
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

namespace ioj::tests {
using memory::commitment_granularity;

struct ThrowingCopy {
    explicit ThrowingCopy(int&) noexcept;
    explicit ThrowingCopy(int&&);

    ThrowingCopy(ThrowingCopy const&);
    ThrowingCopy(ThrowingCopy&&) noexcept;
};

struct ThrowingMove {
    ThrowingMove(ThrowingMove const&) noexcept;
    ThrowingMove(ThrowingMove&&);
};

using FloatArray = VirtualArray<float>;
using Size = FloatArray::size_type;

static_assert(std::same_as<Size, std::uint32_t>);
static_assert(std::constructible_from<FloatArray, Positive<Size>>);
static_assert(std::same_as<decltype(&FloatArray::size), Size (FloatArray::*)() const noexcept>);
static_assert(std::same_as<decltype(&FloatArray::capacity), Size (FloatArray::*)() const noexcept>);
static_assert(std::same_as<decltype(&FloatArray::max_size), Size (FloatArray::*)() const noexcept>);
static_assert(std::same_as<decltype(&FloatArray::reserve), void (FloatArray::*)(Size) noexcept>);
static_assert(
    std::same_as<decltype(&FloatArray::at<FloatArray>), float& (*)(FloatArray&, Size) noexcept>);
static_assert(std::same_as<decltype(&FloatArray::operator[]<FloatArray>),
                           float& (*)(FloatArray&, Size) noexcept>);

static_assert(noexcept(std::declval<FloatArray&>().push_back(std::declval<float const&>())));
static_assert(noexcept(std::declval<FloatArray&>().push_back(0.0f)));
static_assert(noexcept(std::declval<FloatArray&>().emplace_back(0.0f)));

using ThrowingCopyArray = VirtualArray<ThrowingCopy>;
using ThrowingMoveArray = VirtualArray<ThrowingMove>;

static_assert(
    !noexcept(std::declval<ThrowingCopyArray&>().push_back(std::declval<ThrowingCopy const&>())));
static_assert(
    noexcept(std::declval<ThrowingCopyArray&>().push_back(std::declval<ThrowingCopy&&>())));
static_assert(
    noexcept(std::declval<ThrowingMoveArray&>().push_back(std::declval<ThrowingMove const&>())));
static_assert(
    !noexcept(std::declval<ThrowingMoveArray&>().push_back(std::declval<ThrowingMove&&>())));

static_assert(noexcept(std::declval<ThrowingCopyArray&>().emplace_back(std::declval<int&>())));
static_assert(!noexcept(std::declval<ThrowingCopyArray&>().emplace_back(0)));

static_assert(!noexcept(
    std::declval<ThrowingCopyArray&>().unchecked_push_back(std::declval<ThrowingCopy const&>())));
static_assert(noexcept(
    std::declval<ThrowingCopyArray&>().unchecked_push_back(std::declval<ThrowingCopy&&>())));
static_assert(noexcept(
    std::declval<ThrowingMoveArray&>().unchecked_push_back(std::declval<ThrowingMove const&>())));
static_assert(!noexcept(
    std::declval<ThrowingMoveArray&>().unchecked_push_back(std::declval<ThrowingMove&&>())));
static_assert(
    noexcept(std::declval<ThrowingCopyArray&>().unchecked_emplace_back(std::declval<int&>())));
static_assert(!noexcept(std::declval<ThrowingCopyArray&>().unchecked_emplace_back(0)));

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
struct ThrowingElement {
    explicit ThrowingElement(int const initial = 7)
        : value{initial} {
        if (remaining == 0) {
            throw std::runtime_error{"construction failed"};
        }

        if (remaining > 0) {
            --remaining;
        }

        ++live;
    }
    ~ThrowingElement() {
        --live;
        ++destroyed;
    }

    ThrowingElement(ThrowingElement const& other)
        : ThrowingElement{other.value} {}
    ThrowingElement(ThrowingElement&& other)
        : ThrowingElement{other.value} {
        other.value = -1;
    }

    int value;
    static inline int remaining{-1};
    static inline int live{};
    static inline int destroyed{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

template <typename T>
concept CanAddUninitialised = requires(VirtualArray<T>& values) {
    { values.add_uninitialised(1) } -> std::same_as<std::span<T>>;
};
static_assert(CanAddUninitialised<float>);
static_assert(!CanAddUninitialised<ThrowingElement>);

TEST(VirtualArrayTest, InsertsIntoReservedStorage) {
    VirtualArray<ThrowingElement> values;
    values.reserve(6);
    auto const capacity{values.capacity()};
    auto* const base{values.data()};
    ThrowingElement source{11};
    values.push_back(source);
    values.unchecked_push_back(source);
    EXPECT_EQ(source.value, 11);
    values.push_back(std::move(source));
    EXPECT_EQ(source.value, -1);
    source.value = 12;
    values.unchecked_push_back(std::move(source));
    EXPECT_EQ(source.value, -1);
    EXPECT_EQ(&values.emplace_back(13), base + 4);
    EXPECT_EQ(&values.unchecked_emplace_back(14), base + 5);

    ASSERT_EQ(values.size(), 6u);
    EXPECT_EQ(values.capacity(), capacity);
    EXPECT_EQ(values.data(), base);
    constexpr std::array expected{11, 11, 11, 12, 13, 14};
    for (Size index{}; index < expected.size(); ++index) {
        EXPECT_EQ(values[index].value, expected[index]);
    }
}

TEST(VirtualArrayTest, AppendsZeroesAcrossCommitmentBoundaries) {
    FloatArray values;
    auto* const first{&values.emplace_back(9.0f)};
    constexpr Size count{commitment_granularity / sizeof(float)};
    auto const added{values.add_defaulted(count)};
    ASSERT_EQ(values.size(), count + 1);
    EXPECT_EQ(values.capacity(), 2 * count);
    EXPECT_EQ(values.data(), first);
    EXPECT_EQ(values[0], 9.0f);
    ASSERT_EQ(added.data(), first + 1);
    ASSERT_EQ(added.size(), count);
    for (auto const value : added) {
        EXPECT_EQ(value, 0.0f);
    }
}

TEST(VirtualArrayTest, AssignsUninitialisedElementsAndCopiesSpansAcrossCommitmentBoundaries) {
    using Element = std::array<Size, 3>;
    constexpr Size count{commitment_granularity / sizeof(Element)};
    static_assert(commitment_granularity % sizeof(Element) != 0);
    VirtualArray<Element> values;
    std::array<Element, 2> const source{Element{1, 2, 3}, Element{4, 5, 6}};
    values.push_back(source);
    auto* const base{values.data()};
    auto const added{values.add_uninitialised(count)};
    ASSERT_EQ(values.size(), count + 2);
    ASSERT_EQ(added.size(), count);
    ASSERT_EQ(added.data(), base + 2);
    for (Size index{}; index < count; ++index) {
        added[index] = {index, index + 1, index + 2};
    }

    EXPECT_EQ(values.capacity(), 2 * commitment_granularity / sizeof(Element));
    values.push_back(std::span{base, values.size()});
    ASSERT_EQ(values.size(), 2 * (count + 2));
    EXPECT_EQ(values.data(), base);
    EXPECT_EQ(values.capacity(), 3 * commitment_granularity / sizeof(Element));
    for (Size offset : {0u, count + 2}) {
        EXPECT_EQ(values[offset], source[0]);
        EXPECT_EQ(values[offset + 1], source[1]);
        for (Size index{}; index < count; ++index) {
            EXPECT_EQ(values[offset + 2 + index], (Element{index, index + 1, index + 2}));
        }
    }
}

TEST(VirtualArrayTest, UncheckedSpanSelfAppendFillsReservedStorage) {
    FloatArray values;
    values.reserve(2);
    auto const capacity{values.capacity()};
    auto* const base{values.data()};
    auto const half{capacity / 2};
    for (Size index{}; index < half; ++index) {
        values.push_back(static_cast<float>(index + 1));
    }

    values.unchecked_push_back(std::span{values.data(), values.size()});
    ASSERT_EQ(values.size(), capacity);
    EXPECT_EQ(values.capacity(), capacity);
    EXPECT_EQ(values.data(), base);
    for (Size index{}; index < half; ++index) {
        auto const expected{static_cast<float>(index + 1)};
        EXPECT_EQ(values[index], expected);
        EXPECT_EQ(values[half + index], expected);
    }
}

TEST(VirtualArrayTest, EmptyAppendsPreserveStorageAndEnd) {
    FloatArray values;
    auto const check_empty = [&] {
        auto* const last{values.end()};
        auto const size{values.size()};
        auto const capacity{values.capacity()};
        auto const defaulted{values.add_defaulted(0)};
        auto const uninitialised{values.add_uninitialised(0)};
        values.push_back(std::span<float const>{});
        values.unchecked_push_back(std::span<float const>{});
        EXPECT_TRUE(defaulted.empty());
        EXPECT_TRUE(uninitialised.empty());
        EXPECT_EQ(defaulted.data(), last);
        EXPECT_EQ(uninitialised.data(), last);
        EXPECT_EQ(values.end(), last);
        EXPECT_EQ(values.size(), size);
        EXPECT_EQ(values.capacity(), capacity);
    };

    check_empty();
    values.push_back(2.0f);
    check_empty();
    EXPECT_EQ(values[0], 2.0f);
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
TEST(VirtualArrayTest, RollsBackFailedConstructionAndReusesStorage) {
    ASSERT_EQ(ThrowingElement::live, 0);
    ThrowingElement::destroyed = 0;
    {
        VirtualArray<ThrowingElement> values;
        values.emplace_back(42);
        auto const check_prefix = [&] {
            ASSERT_EQ(values.size(), 1u);
            EXPECT_EQ(values[0].value, 42);
            EXPECT_EQ(ThrowingElement::live, 1);
        };

        ThrowingElement::remaining = 0;
        EXPECT_THROW(values.emplace_back(), std::runtime_error);
        check_prefix();
        ThrowingElement::remaining = 2;
        EXPECT_THROW(values.add_defaulted(3), std::runtime_error);
        check_prefix();
        EXPECT_EQ(ThrowingElement::destroyed, 2);

        ThrowingElement::remaining = -1;
        auto const added{values.add_defaulted(2)};
        ASSERT_EQ(values.size(), 3u);
        EXPECT_EQ(added[0].value, 7);
        EXPECT_EQ(added[1].value, 7);
        auto const source{std::span{values.data(), values.size()}};
        ThrowingElement::remaining = 1;
        EXPECT_THROW(values.push_back(source), std::runtime_error);
        ThrowingElement::remaining = -1;
        ASSERT_EQ(values.size(), 3u);
        EXPECT_EQ(ThrowingElement::live, 3);
        EXPECT_EQ(ThrowingElement::destroyed, 3);

        ThrowingElement::remaining = 1;
        EXPECT_THROW(values.unchecked_push_back(source), std::runtime_error);
        ThrowingElement::remaining = -1;
        ASSERT_EQ(values.size(), 3u);
        EXPECT_EQ(values[0].value, 42);
        EXPECT_EQ(values[1].value, 7);
        EXPECT_EQ(values[2].value, 7);
        EXPECT_EQ(ThrowingElement::live, 3);
        EXPECT_EQ(ThrowingElement::destroyed, 4);

        values.push_back(source);
        ASSERT_EQ(values.size(), 6u);
        EXPECT_EQ(ThrowingElement::live, 6);
        for (Size offset : {0u, 3u}) {
            EXPECT_EQ(values[offset].value, 42);
            EXPECT_EQ(values[offset + 1].value, 7);
            EXPECT_EQ(values[offset + 2].value, 7);
        }
    }
    EXPECT_EQ(ThrowingElement::live, 0);
    EXPECT_EQ(ThrowingElement::destroyed, 10);
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

TEST(VirtualArrayTest, ClampsCommitmentRoundedMaximumWithoutCommittingStorage) {
    constexpr auto maximum{std::numeric_limits<Size>::max()};
    FloatArray values{Positive<Size>{maximum}};
    EXPECT_EQ(values.max_size(), maximum);
    EXPECT_EQ(values.capacity(), 0u);
    EXPECT_EQ(values.data(), nullptr);
}

TEST(VirtualArrayTest, PreservesValuesAndAddressesAcrossCommitmentBoundaries) {
    using Element = std::array<std::size_t, 3>;
    ASSERT_NE(commitment_granularity % sizeof(Element), 0u);

    constexpr auto requested{static_cast<Size>(2 * commitment_granularity / sizeof(Element) + 1)};
    VirtualArray<Element> values{Positive<Size>::make(requested)};
    EXPECT_EQ(values.data(), nullptr);
    EXPECT_EQ(values.capacity(), 0u);
    EXPECT_EQ(values.max_size(), 3 * commitment_granularity / sizeof(Element));

    Element const initial{0, 1, 2};
    values.push_back(initial);
    auto* const first{&values[0]};
    for (std::size_t commitments{1}; commitments < 3; ++commitments) {
        auto const limit{static_cast<Size>(commitments * commitment_granularity / sizeof(Element))};
        for (auto index{values.size()}; index < limit; ++index) {
            values.push_back(Element{index, index + 1, index + 2});
        }
        EXPECT_EQ(values.capacity(), limit);

        auto* const previous{&values[limit - 1]};
        values.push_back(Element{limit, limit + 1, limit + 2});
        EXPECT_EQ(values.capacity(), (commitments + 1) * commitment_granularity / sizeof(Element));
        EXPECT_EQ(&values.at(limit - 1), previous);
        EXPECT_EQ(values.data(), first);
    }

    auto const& result{values};
    ASSERT_EQ(result.size(), requested);
    Size index{};
    for (auto const& element : result) {
        EXPECT_EQ(element, (Element{index, index + 1, index + 2}));
        ++index;
    }
    EXPECT_EQ(index, result.size());
}

TEST(VirtualArrayTest, RemovePrefixPreservesOrderAndReusesStorage) {
    FloatArray values;
    constexpr std::array source{1.f, 2.f, 3.f, 4.f, 5.f};
    values.push_back(source);
    auto* const base{values.data()};
    auto const capacity{values.capacity()};

    values.remove_prefix(0);
    ASSERT_EQ(values.size(), source.size());
    EXPECT_EQ(values.data(), base);
    EXPECT_EQ(values.capacity(), capacity);
    for (Size index{}; index < source.size(); ++index) {
        EXPECT_EQ(values[index], source[index]);
    }

    values.remove_prefix(2);
    ASSERT_EQ(values.size(), 3u);
    EXPECT_EQ(values[0], 3.f);
    EXPECT_EQ(values[1], 4.f);
    EXPECT_EQ(values[2], 5.f);
    EXPECT_EQ(values.data(), base);
    EXPECT_EQ(values.capacity(), capacity);

    values.remove_prefix(values.size());
    EXPECT_TRUE(values.empty());
    EXPECT_EQ(values.data(), base);
    EXPECT_EQ(values.capacity(), capacity);
    EXPECT_EQ(&values.emplace_back(6.f), base);
    EXPECT_EQ(values[0], 6.f);
}

TEST(VirtualArrayTest, RemoveSuffixDestroysOnlyTheTailAndReusesStorage) {
    TrackedElement::destructions = {};
    VirtualArray<TrackedElement> values;
    auto* const first{&values.emplace_back(0u)};
    auto* const second{&values.emplace_back(1u)};
    values.emplace_back(2u);
    auto const capacity{values.capacity()};

    values.remove_suffix(0);
    ASSERT_EQ(values.size(), 3u);
    values.remove_suffix(2);
    ASSERT_EQ(values.size(), 1u);
    EXPECT_EQ(&values[0], first);
    EXPECT_EQ(values[0].index, 0u);
    EXPECT_EQ(TrackedElement::destructions[0], 0u);
    EXPECT_EQ(TrackedElement::destructions[1], 1u);
    EXPECT_EQ(TrackedElement::destructions[2], 1u);
    EXPECT_EQ(&values.emplace_back(3u), second);

    values.remove_suffix(values.size());
    EXPECT_TRUE(values.empty());
    EXPECT_EQ(values.data(), first);
    EXPECT_EQ(values.capacity(), capacity);
    for (auto const count : TrackedElement::destructions) {
        EXPECT_EQ(count, 1u);
    }
}

TEST(VirtualArrayTest, ClearDestroysElementsAndReusesStorage) {
    TrackedElement::destructions = {};
    VirtualArray<TrackedElement> values;
    auto* const first{&values.emplace_back(0u)};
    values.emplace_back(1u);
    auto const capacity{values.capacity()};

    values.clear();
    EXPECT_TRUE(values.empty());
    EXPECT_EQ(TrackedElement::destructions[0], 1u);
    EXPECT_EQ(TrackedElement::destructions[1], 1u);
    EXPECT_EQ(values.capacity(), capacity);
    EXPECT_EQ(&values.emplace_back(2u), first);
}

TEST(VirtualArrayTest, ReservesAndTransfersNonTrivialElements) {
    constexpr auto per_commitment{
        static_cast<Size>(commitment_granularity / sizeof(TrackedElement))};
    TrackedElement::constructions = 0;
    TrackedElement::destructions = {};
    {
        VirtualArray<TrackedElement> values{Positive<Size>::make(per_commitment + 1)};
        values.reserve(0);
        EXPECT_EQ(values.data(), nullptr);
        EXPECT_EQ(values.capacity(), 0u);
        EXPECT_EQ(values.begin(), values.end());

        values.reserve(per_commitment);
        EXPECT_TRUE(values.empty());
        EXPECT_EQ(values.capacity(), per_commitment);
        EXPECT_EQ(TrackedElement::constructions, 0u);

        auto& first{values.emplace_back(0u)};
        values.reserve(per_commitment + 1);
        EXPECT_EQ(values.size(), 1u);
        EXPECT_EQ(values.capacity(), values.max_size());
        EXPECT_EQ(TrackedElement::constructions, 1u);
        auto& second{values.emplace_back(1u)};

        auto moved{std::move(values)};
        EXPECT_TRUE(values.empty());
        EXPECT_EQ(values.begin(), values.end());
        EXPECT_EQ(values.data(), nullptr);
        EXPECT_EQ(values.max_size(), 2 * per_commitment);
        ASSERT_EQ(moved.size(), 2u);
        EXPECT_EQ(&moved[0], &first);
        EXPECT_EQ(&moved.at(1), &second);

        VirtualArray<TrackedElement> destination;
        destination.emplace_back(2u);
        destination = std::move(moved);
        EXPECT_EQ(TrackedElement::destructions[2], 1u);
        EXPECT_TRUE(moved.empty());
        EXPECT_EQ(moved.data(), nullptr);
        EXPECT_EQ(moved.max_size(), 2 * per_commitment);
        moved.emplace_back(3u);

        auto& alias{destination};
        destination = std::move(alias);
        ASSERT_EQ(destination.size(), 2u);
        EXPECT_EQ(destination.max_size(), 2 * per_commitment);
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

TEST(VirtualArrayDeathTest, RejectsReservationBeyondRegion) {
    FloatArray values{Positive<Size>{1}};
    EXPECT_DEATH(values.reserve(values.max_size() + 1), "VirtualArray reservation exceeded");
    values.push_back(1.0f);
    EXPECT_DEATH(values.add_defaulted(values.max_size()), "VirtualArray reservation exceeded");
    EXPECT_DEATH(values.add_uninitialised(std::numeric_limits<Size>::max()),
                 "VirtualArray reservation exceeded");

    values.add_defaulted(values.max_size() - values.size());
    EXPECT_DEATH(values.emplace_back(2.0f), "VirtualArray capacity exhausted");
}

TEST(VirtualArrayDeathTest, RejectsUnrepresentablePageCount) {
    using LargeElement = std::array<std::byte, 12 * 1024>;
    ASSERT_GT(sizeof(LargeElement), memory::os_page_size);
    constexpr Size limit{memory::VirtualRegion::max_capacity_pages.value * memory::os_page_size /
                         sizeof(LargeElement)};
    VirtualArray<LargeElement> values{Positive<Size>{limit}};
    EXPECT_EQ(values.max_size(), limit);
    EXPECT_EQ(values.data(), nullptr);
    EXPECT_DEATH(VirtualArray<LargeElement>{Positive<Size>{limit + 1}},
                 "VirtualArray page count overflows");
    constexpr auto maximum{std::numeric_limits<Size>::max()};
    EXPECT_DEATH(VirtualArray<LargeElement>{Positive<Size>{maximum}},
                 "VirtualArray page count overflows");
}
}
