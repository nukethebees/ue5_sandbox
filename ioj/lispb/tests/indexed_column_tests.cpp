#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declarations.h>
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
using MemberColumn = IndexedColumn<int, OneBasedIndex<ChildOccurrenceId>>;
using TypeColumn =
    IndexedColumn<int, ZeroBasedIndex<schema::TypeId, std::numeric_limits<std::uint32_t>::max()>>;

template <typename Column, typename Id>
concept CanIndex = requires(Column& column, Id id) { column[id]; };

static_assert(CanIndex<MemberColumn, ChildOccurrenceId>);
static_assert(CanIndex<MemberColumn, std::size_t>);
static_assert(!CanIndex<MemberColumn, ParameterId>);
static_assert(!CanIndex<MemberColumn, DeclarationHandle>);
static_assert(!CanIndex<MemberColumn, schema::ChildOccurrenceId>);
static_assert(std::ranges::contiguous_range<MemberColumn>);
static_assert(sizeof(MemberColumn) == sizeof(std::vector<int>));
static_assert(alignof(MemberColumn) == alignof(std::vector<int>));
static_assert(std::is_same_v<decltype(std::declval<MemberColumn&>()[ChildOccurrenceId{1}]), int&>);
static_assert(std::is_same_v<decltype(std::declval<MemberColumn const&>()[ChildOccurrenceId{1}]),
                             int const&>);
}

TEST(IndexedColumn, UsesExplicitIndexConventionsAndNumericAccess) {
    MemberColumn members{10, 20};
    TypeColumn types{30, 40};
    EXPECT_EQ(members[ChildOccurrenceId{1}], 10);
    EXPECT_EQ(types[schema::TypeId{0}], 30);
    members[ChildOccurrenceId{2}] = 50;
    EXPECT_EQ(members[1], 50);
    EXPECT_EQ(std::as_const(members)[ChildOccurrenceId{2}], 50);
    EXPECT_EQ(std::as_const(types)[schema::TypeId{1}], 40);
}

TEST(IndexedColumn, SupportsProxyReferencesAndCustomAllocators) {
    IndexedColumn<bool, OneBasedIndex<ChildOccurrenceId>> flags{false, true};
    flags[ChildOccurrenceId{1}] = true;
    EXPECT_TRUE(flags[0]);
    EXPECT_TRUE(std::as_const(flags)[ChildOccurrenceId{2}]);

    std::array<std::byte, 1024> buffer{};
    std::pmr::monotonic_buffer_resource memory{
        buffer.data(), buffer.size(), std::pmr::null_memory_resource()};
    IndexedColumn<int, OneBasedIndex<ChildOccurrenceId>, std::pmr::polymorphic_allocator<int>>
        values{&memory};
    values.push_back(42);
    EXPECT_EQ(values[ChildOccurrenceId{1}], 42);
    EXPECT_EQ(values.get_allocator().resource(), &memory);
}

#ifndef NDEBUG
TEST(IndexedColumnDeathTest, RejectsInvalidHandlesWrongKindsAndMissingRows) {
    MemberColumn members{1};
    TypeColumn types{2};
    EXPECT_DEATH(static_cast<void>(members[ChildOccurrenceId{}]), "");
    EXPECT_DEATH(static_cast<void>(members[ChildOccurrenceId{2}]), "");
    EXPECT_DEATH(static_cast<void>(types[schema::TypeId{}]), "");
    RecordSchemas records;
    auto const record{records.append()};
    records.cpp_projection[record] = CppProjection{};
    EXPECT_DEATH(static_cast<void>(records.name[DeclarationHandle{}]), "");
    EXPECT_DEATH(static_cast<void>(records.name[DeclarationHandle{
                     (static_cast<std::uint32_t>(LanguageKeyword::enum_) << 24) | 1}]),
                 "");
    EXPECT_DEATH(static_cast<void>(records.name[DeclarationHandle{record.value + 1}]), "");
    NormalModuleSchemas modules;
    static_cast<void>(modules.append());
    EXPECT_DEATH(static_cast<void>(modules.settings[ModuleHandle{
                     (static_cast<std::uint32_t>(LanguageKeyword::settings_module) << 24) | 1}]),
                 "");
    ChildOccurrences fields;
    static_cast<void>(fields.append());
    EXPECT_DEATH(static_cast<void>(fields.bits[ChildOccurrenceId{2}]), "");
}
#endif
}
