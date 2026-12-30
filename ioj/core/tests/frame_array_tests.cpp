#include <ioj/frame_array.h>
#include <ioj/memory/memory_resource.h>
#include <ioj/testing/move_only_value.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>
#include <utility>

namespace ioj_core_frame_array_tests {
struct TrackedValue {
    explicit TrackedValue(std::int32_t const initial_value = 0) noexcept
        : value{initial_value} {
        ++live_count;
    }

    TrackedValue(TrackedValue const& other) noexcept
        : value{other.value} {
        ++copy_count;
        ++live_count;
    }

    TrackedValue(TrackedValue&& other) noexcept
        : value{other.value} {
        ++move_count;
        ++live_count;
        other.value = -1;
    }

    auto operator=(TrackedValue const& other) -> TrackedValue& {
        value = other.value;
        return *this;
    }

    auto operator=(TrackedValue&& other) noexcept -> TrackedValue& {
        value = other.value;
        other.value = -1;
        return *this;
    }

    ~TrackedValue() {
        ++destruction_count;
        --live_count;
    }

    static void reset_counts() {
        ASSERT_EQ(live_count, 0);
        copy_count = 0;
        move_count = 0;
        destruction_count = 0;
    }

    std::int32_t value{};
    inline static std::int32_t live_count{};
    inline static std::int32_t copy_count{};
    inline static std::int32_t move_count{};
    inline static std::int32_t destruction_count{};
};

using ioj::testing::MoveOnlyValue;

struct Allocation {
    void* pointer{};
    std::size_t bytes{};
    std::size_t alignment{};
};

struct RecordingResource final : ioj::memory::MemoryResource {
    auto allocate(std::size_t const bytes, std::size_t const alignment) noexcept -> void* override {
        assert(used < allocations.size());
        auto* const pointer{ioj::memory::new_delete_resource().allocate(bytes, alignment)};
        if (pointer != nullptr) {
            allocations[used++] = {pointer, bytes, alignment};
            ++outstanding;
        }

        return pointer;
    }

    void deallocate(void* const pointer,
                    std::size_t const bytes,
                    std::size_t const alignment) noexcept override {
        ASSERT_NE(pointer, nullptr);
        auto const records{std::span{allocations}.first(used)};
        auto const found{std::ranges::find(records, pointer, &Allocation::pointer)};
        ASSERT_NE(found, records.end());
        EXPECT_EQ(found->bytes, bytes);
        EXPECT_EQ(found->alignment, alignment);
        found->pointer = nullptr;
        --outstanding;
        ioj::memory::new_delete_resource().deallocate(pointer, found->bytes, found->alignment);
    }

    std::array<Allocation, 16> allocations{};
    std::size_t used{};
    std::uint32_t outstanding{};
};

struct NullResource final : ioj::memory::MemoryResource {
    auto allocate(std::size_t, std::size_t) noexcept -> void* override { return nullptr; }
    void deallocate(void*, std::size_t, std::size_t) noexcept override {}
};

struct ThrowingValue {
    ThrowingValue();
    explicit ThrowingValue(std::int32_t);
    ThrowingValue(ThrowingValue const&);
    ThrowingValue(ThrowingValue&&) noexcept;
    auto operator=(ThrowingValue&&) noexcept(false) -> ThrowingValue&;
};

struct ThrowingMove {
    ThrowingMove(ThrowingMove&&) noexcept(false);
};

struct ThrowingDestructor {
    ThrowingDestructor(ThrowingDestructor&&) noexcept;
    ~ThrowingDestructor() noexcept(false);
};

template <typename T>
concept FrameArrayElement = requires { typename ioj::FrameArray<T>; };

template <typename Array>
concept CopiesElements =
    requires(Array& array, typename decltype(array.view())::element_type const& value) {
        array.push_back(value);
    };

template <typename Array>
concept EmplacesInteger = requires(Array& array) { array.emplace_back(1); };

template <typename Array>
concept ResizesElements = requires(Array& array) { array.resize(1); };

template <typename Array>
concept ResizesUninitialised = requires(Array& array) { array.resize_uninitialised(1); };

template <typename Array>
concept RemovesElements = requires(Array& array) { array.remove_at_swap(0); };

TEST(IojCoreFrameArray, BorrowsStorageAndHasFixedIdentity) {
    using Array = ioj::FrameArray<std::int32_t>;

    static_assert(std::is_nothrow_default_constructible_v<Array>);
    static_assert(!std::is_copy_constructible_v<Array>);
    static_assert(!std::is_move_constructible_v<Array>);
    static_assert(std::is_same_v<Array::size_type, std::uint32_t>);
    static_assert(std::is_same_v<decltype(std::declval<Array const&>().size()), Array::size_type>);
    static_assert(std::is_same_v<decltype(std::declval<Array&>().begin()), std::int32_t*>);
    static_assert(
        std::is_same_v<decltype(std::declval<Array const&>().begin()), std::int32_t const*>);
    static_assert(FrameArrayElement<MoveOnlyValue>);
    static_assert(!FrameArrayElement<ThrowingMove>);
    static_assert(!FrameArrayElement<ThrowingDestructor>);
    static_assert(CopiesElements<Array>);
    static_assert(!CopiesElements<ioj::FrameArray<MoveOnlyValue>>);
    static_assert(!ResizesElements<ioj::FrameArray<MoveOnlyValue>>);
    static_assert(ResizesUninitialised<ioj::FrameArray<float>>);
    static_assert(!ResizesUninitialised<ioj::FrameArray<TrackedValue>>);
    static_assert(RemovesElements<ioj::FrameArray<MoveOnlyValue>>);

    using Restricted = ioj::FrameArray<ThrowingValue>;
    static_assert(!RemovesElements<Restricted>);
    static_assert(!CopiesElements<Restricted>);
    static_assert(!ResizesElements<Restricted>);
    static_assert(!EmplacesInteger<Restricted>);
    static_assert(noexcept(std::declval<Restricted&>().push_back(std::declval<ThrowingValue&&>())));
    static_assert(
        noexcept(std::declval<Restricted&>().emplace_back(std::declval<ThrowingValue&&>())));

    static_assert(!std::is_copy_assignable_v<Array>);
    static_assert(!std::is_move_assignable_v<Array>);
    static_assert(std::is_nothrow_constructible_v<Array, ioj::memory::MemoryResource*>);
    static_assert(std::is_nothrow_destructible_v<Array>);

    Array values;
    static_assert(std::is_void_v<decltype(values.push_back(std::declval<std::int32_t const&>()))>);
    static_assert(std::is_void_v<decltype(values.push_back(1))>);
    static_assert(std::is_same_v<decltype(values.emplace_back(1)), std::int32_t&>);
    static_assert(noexcept(values.pop_back()));
    static_assert(noexcept(values.reserve(1)));
    static_assert(noexcept(values.resize(1)));
    static_assert(noexcept(values.resize_uninitialised(1)));
    static_assert(noexcept(values.push_back(std::declval<std::int32_t const&>())));
    static_assert(noexcept(values.emplace_back(1)));
    static_assert(noexcept(values.remove_at_swap(0)));
    static_assert(noexcept(values.clear()));

    EXPECT_TRUE(values.empty());
    EXPECT_EQ(values.view().size(), 0);
    EXPECT_EQ(values.begin(), values.end());
    EXPECT_EQ(std::as_const(values).begin(), std::as_const(values).end());
}

TEST(IojCoreFrameArray, PushesEmplacesAndExposesNativeViews) {
    TrackedValue::reset_counts();
    ioj::FrameArray<TrackedValue> values;
    values.reserve(3);
    TrackedValue copied_source{10};
    TrackedValue moved_source{20};

    values.push_back(copied_source);
    values.push_back(std::move(moved_source));
    auto& emplaced{values.emplace_back(30)};
    std::span<TrackedValue> mutable_view{values};
    std::span<TrackedValue const> const_view{std::as_const(values)};

    EXPECT_EQ(values[0].value, 10);
    EXPECT_EQ(values[1].value, 20);
    EXPECT_EQ(&emplaced, values.data() + 2);
    EXPECT_EQ(copied_source.value, 10);
    // NOLINTNEXTLINE(bugprone-use-after-move): Verify the defined moved-from state.
    EXPECT_EQ(moved_source.value, -1);
    EXPECT_EQ(TrackedValue::copy_count, 1);
    EXPECT_EQ(TrackedValue::move_count, 1);
    EXPECT_EQ(mutable_view.size(), 3);
    EXPECT_EQ(const_view[2].value, 30);
}

TEST(IojCoreFrameArray, ReservesReusesAndIteratesWithConstCorrectness) {
    ioj::FrameArray<std::int32_t> values;
    values.reserve(4);
    values.push_back(1);
    auto* const reserved_data{values.data()};
    values.push_back(2);
    values.push_back(3);
    values.push_back(4);

    for (std::int32_t& value : values) {
        value *= 10;
    }
    auto const& const_values{values};
    std::int32_t sum{};
    for (std::int32_t const value : const_values) {
        sum += value;
    }

    values.clear();
    values.push_back(50);
    EXPECT_EQ(reserved_data, values.data());
    EXPECT_EQ(values[0], 50);
    EXPECT_EQ(sum, 100);
}

TEST(IojCoreFrameArray, DestroysActiveValuesAndSupportsMoveOnlyValues) {
    TrackedValue::reset_counts();
    {
        ioj::FrameArray<TrackedValue> values;
        values.reserve(3);
        values.emplace_back(10);
        values.emplace_back(20);
        values.emplace_back(30);
        EXPECT_EQ(TrackedValue::live_count, 3);

        values.clear();
        EXPECT_EQ(TrackedValue::live_count, 0);
        EXPECT_EQ(TrackedValue::destruction_count, 3);
    }

    ioj::FrameArray<MoveOnlyValue> values;
    MoveOnlyValue source{10};
    values.push_back(std::move(source));
    values.emplace_back(20);

    // NOLINTNEXTLINE(bugprone-use-after-move): Verify the defined moved-from state.
    EXPECT_EQ(source.value, -1);
    EXPECT_EQ(values[0].value, 10);
    EXPECT_EQ(values[1].value, 20);
}

TEST(IojCoreFrameArray, ResizesRemovesAndPreservesValuesThroughGrowth) {
    ioj::FrameArray<std::int32_t> values;
    values.resize(3);
    values[0] = 10;
    values[1] = 20;
    values[2] = 30;
    values.remove_at_swap(1);

    ASSERT_EQ(values.size(), 2);
    EXPECT_EQ(values[0], 10);
    EXPECT_EQ(values[1], 30);

    for (std::int32_t index{}; index < 2048; ++index) {
        values.push_back(index);
    }
    EXPECT_EQ(values.size(), 2050);
    EXPECT_EQ(values[2], 0);
    EXPECT_EQ(values[2049], 2047);
}

TEST(IojCoreFrameArray, ResizesUninitialisedAndReusesStorageAfterShrinking) {
    ioj::FrameArray<float> values;
    values.resize_uninitialised(2);
    ASSERT_EQ(values.size(), 2);
    values[0] = 1.0f;
    values[1] = 2.0f;

    values.resize_uninitialised(3);
    ASSERT_EQ(values.size(), 3);
    EXPECT_EQ(values[0], 1.0f);
    EXPECT_EQ(values[1], 2.0f);
    values[2] = 3.0f;
    auto* const storage{values.data()};

    values.resize_uninitialised(1);
    ASSERT_EQ(values.size(), 1);
    values.resize_uninitialised(3);
    ASSERT_EQ(values.size(), 3);
    EXPECT_EQ(values.data(), storage);
    EXPECT_EQ(values[0], 1.0f);

    values.resize_uninitialised(0);
    EXPECT_TRUE(values.empty());
}

TEST(IojCoreFrameArray, MatchesAllocationSizesAndAlignmentsAndRetainsClearedStorage) {
    struct alignas(256) AlignedValue {
        std::int32_t value{};
    };

    RecordingResource resource;
    {
        ioj::FrameArray<AlignedValue> values{&resource};
        values.reserve(0);
        values.clear();
        EXPECT_EQ(resource.used, 0);

        values.reserve(3);
        ASSERT_EQ(resource.used, 1);
        EXPECT_EQ(resource.allocations[0].bytes, 3 * sizeof(AlignedValue));
        EXPECT_EQ(resource.allocations[0].alignment, alignof(AlignedValue));
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(values.data()) % alignof(AlignedValue), 0);
        values.resize(3);
        values[0].value = 42;
        values.emplace_back(7);
        EXPECT_EQ(values[0].value, 42);
        EXPECT_EQ(values[3].value, 7);
        EXPECT_EQ(resource.outstanding, 1);

        auto* const storage{values.data()};
        auto const allocation_count{resource.used};
        values.clear();
        values.reserve(1);
        values.resize(4);
        EXPECT_EQ(values.data(), storage);
        EXPECT_EQ(resource.used, allocation_count);
        EXPECT_EQ(values[0].value, 0);
    }
    EXPECT_EQ(resource.outstanding, 0);
}

TEST(IojCoreFrameArray, ShrinksAndRemovesExactlyTheActiveElements) {
    TrackedValue::reset_counts();
    RecordingResource resource;
    {
        ioj::FrameArray<TrackedValue> values{&resource};
        values.resize(4);
        auto* const storage{values.data()};
        values[3].value = 30;
        values.remove_at_swap(1);
        EXPECT_EQ(values[1].value, 30);
        EXPECT_EQ(TrackedValue::live_count, 3);
        values.remove_at_swap(2);
        values.resize(1);
        EXPECT_EQ(TrackedValue::live_count, 1);
        values.resize(3);
        EXPECT_EQ(values[1].value, 0);
        EXPECT_EQ(values[2].value, 0);
        EXPECT_EQ(values.data(), storage);

        values[0].value = 10;
        values[1].value = 20;
        auto const destructions{TrackedValue::destruction_count};
        values.pop_back();
        ASSERT_EQ(values.size(), 2);
        EXPECT_EQ(TrackedValue::destruction_count, destructions + 1);
        EXPECT_EQ(TrackedValue::live_count, 2);
        EXPECT_EQ(values[0].value, 10);
        EXPECT_EQ(values[1].value, 20);
        EXPECT_EQ(values.data(), storage);

        values.clear();
        EXPECT_EQ(TrackedValue::live_count, 0);
        values.emplace_back(99);
    }
    EXPECT_EQ(TrackedValue::live_count, 0);
    EXPECT_EQ(resource.outstanding, 0);

    ioj::FrameArray<int> scalars{&resource};
    scalars.resize(2);
    EXPECT_EQ(scalars[0], 0);
    EXPECT_EQ(scalars[1], 0);
    scalars[1] = 99;
    scalars.resize(1);
    scalars.resize(3);
    EXPECT_EQ(scalars[1], 0);
    EXPECT_EQ(scalars[2], 0);
}

TEST(IojCoreFrameArray, ConsumesAliasedArgumentsBeforeGrowingStorage) {
    RecordingResource resource;
    {
        ioj::FrameArray<TrackedValue> values{&resource};
        values.reserve(1);
        values.emplace_back(42);
        values.push_back(values[0]);
        EXPECT_EQ(values[0].value, 42);
        EXPECT_EQ(values[1].value, 42);
        values.emplace_back(values[0].value);
        EXPECT_EQ(values[0].value, 42);
        EXPECT_EQ(values[2].value, 42);
    }
    EXPECT_EQ(TrackedValue::live_count, 0);

    {
        ioj::FrameArray<MoveOnlyValue> values{&resource};
        values.reserve(1);
        values.emplace_back(17);
        values.push_back(std::move(values[0]));
        EXPECT_EQ(values[0].value, -1);
        EXPECT_EQ(values[1].value, 17);
        values.reserve(8);
        EXPECT_EQ(values[1].value, 17);
    }
    EXPECT_EQ(resource.outstanding, 0);
}

TEST(IojCoreFrameArrayDeathTest, RejectsNullAllocation) {
    NullResource resource;
    ioj::FrameArray<int> values{&resource};
    EXPECT_DEATH(values.emplace_back(9), "FrameArray allocation failed");
}
}
