#include <lispb/indexed_column.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/indices.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <memory_resource>
#include <ranges>
#include <type_traits>
#include <utility>

namespace lispb::cpp {
namespace {
using MemberColumn = IndexedColumn<int, OneBasedIndex<ResolvedChildId>>;
using SoaColumn =
    IndexedColumn<int, ZeroBasedIndex<SoaColumnId, std::numeric_limits<std::uint32_t>::max()>>;

template <typename Column, typename Id>
concept CanIndex = requires(Column& column, Id id) { column[id]; };

static_assert(CanIndex<MemberColumn, ResolvedChildId>);
static_assert(CanIndex<MemberColumn, std::size_t>);
static_assert(!CanIndex<MemberColumn, ParameterId>);
static_assert(!CanIndex<MemberColumn, TypeId>);
static_assert(!CanIndex<MemberColumn, SoaColumnId>);
static_assert(std::ranges::contiguous_range<MemberColumn>);
static_assert(sizeof(MemberColumn) == sizeof(std::vector<int>));
static_assert(alignof(MemberColumn) == alignof(std::vector<int>));
static_assert(std::is_same_v<decltype(std::declval<MemberColumn&>()[ResolvedChildId{1}]), int&>);
static_assert(
    std::is_same_v<decltype(std::declval<MemberColumn const&>()[ResolvedChildId{1}]), int const&>);
}

TEST(IndexedColumn, UsesExplicitIndexConventionsAndNumericAccess) {
    MemberColumn members{10, 20};
    SoaColumn columns{30, 40};
    EXPECT_EQ(members[ResolvedChildId{1}], 10);
    EXPECT_EQ(columns[SoaColumnId{0}], 30);
    members[ResolvedChildId{2}] = 50;
    EXPECT_EQ(members[1], 50);
    EXPECT_EQ(std::as_const(members)[ResolvedChildId{2}], 50);
    EXPECT_EQ(std::as_const(columns)[SoaColumnId{1}], 40);
}

TEST(IndexedColumn, SupportsProxyReferencesAndCustomAllocators) {
    IndexedColumn<bool, OneBasedIndex<ResolvedChildId>> flags{false, true};
    flags[ResolvedChildId{1}] = true;
    EXPECT_TRUE(flags[0]);
    EXPECT_TRUE(std::as_const(flags)[ResolvedChildId{2}]);

    std::array<std::byte, 1024> buffer{};
    std::pmr::monotonic_buffer_resource memory{
        buffer.data(), buffer.size(), std::pmr::null_memory_resource()};
    IndexedColumn<int, OneBasedIndex<ResolvedChildId>, std::pmr::polymorphic_allocator<int>> values{
        &memory};
    values.push_back(42);
    EXPECT_EQ(values[ResolvedChildId{1}], 42);
    EXPECT_EQ(values.get_allocator().resource(), &memory);
}

}
