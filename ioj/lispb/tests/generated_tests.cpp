#include "Mixed.h"
#include "PackedEnums.h"
#include "PackedLookup.h"
#include "PackedValues.h"
#include "PlainEnums.h"
#include "Records.h"
#include "ScalarValues.h"
#include "UnifiedPacked.h"
#include <ioj/aggregate_fields.h>
#include <ioj/enum_array.h>
#include <ioj/range_fits.h>

#include <gtest/gtest.h>

#include <array>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <limits>
#include <type_traits>
#include <unordered_set>

template <>
struct std::hash<ioj::packed_lookup_fixture::CustomByte> {
    auto operator()(ioj::packed_lookup_fixture::CustomByte const& value) const noexcept
        -> std::size_t {
        return 200U + value.value();
    }
};

template <>
struct std::formatter<ioj::packed_lookup_fixture::CustomByte> : std::formatter<unsigned> {
    template <typename FormatContext>
    auto format(ioj::packed_lookup_fixture::CustomByte const& value, FormatContext& ctx) const ->
        typename FormatContext::iterator {
        return std::formatter<unsigned>::format(100U + value.value(), ctx);
    }
};

namespace {

using namespace codegen_compile_fixture;

TEST(GeneratedRecords, PreserveAggregateDefaultsAndComparisons) {
    static_assert(std::is_aggregate_v<mixed::ValueDefaults>);
    static_assert(std::is_trivially_default_constructible_v<mixed::Uninitialized>);
    static_assert(!std::is_trivially_default_constructible_v<mixed::ValueDefaults>);

    mixed::ValueDefaults const value{.uninitialized = 1};
    EXPECT_EQ(value, (mixed::ValueDefaults{1, 0, 7}));

    constexpr mixed::SpanValue span{.offset = 4, .count = 3};
    static_assert(span > mixed::SpanValue{});
}

TEST(GeneratedRecords, NamespaceShorteningPreservesTypeLookup) {
    mixed::NamespaceLookup values{};
    static_assert(std::is_same_v<decltype(values.local), mixed::Position>);
    static_assert(std::is_same_v<decltype(values.parent), ApiPair>);
    mixed::HiddenLookup hidden;
    static_assert(std::is_same_v<decltype(hidden.token), mixed::Position>);
    EXPECT_EQ(hidden.position, 7);
}

TEST(GeneratedMixedModule, ResolvesForwardPhysicalDependenciesAcrossDeclarationKinds) {
    mixed::Event const event{
        .tag = mixed::Kind::Data,
        .payload = {.data = {.payload = {.position = {.x = 3.0f, .y = 4.0f}}}},
    };
    EXPECT_EQ(event.payload.data.payload.position.x, 3.0f);
}

TEST(GeneratedPackedValue, DistinguishesRawStorageFromFieldsAndPreservesNeighbouringBits) {
    static_assert(!std::is_convertible_v<std::uint8_t, PackedSingle>);
    constexpr PackedSingle field{std::uint8_t{3}};
    constexpr auto raw{PackedSingle::from_raw(std::uint8_t{0x83})};
    static_assert(field.raw_value() == 3);
    static_assert(raw.raw_value() == 0x83);
    static_assert(raw.value() == 3);

    constexpr FighterState fighter{0x123456u, PackedState::Ab};
    static_assert(fighter.raw_value() == 0xAB123456u);

    auto value{FighterState::from_raw(0xAB123456u)};
    EXPECT_EQ(value.entity_index(), 0x123456u);
    EXPECT_EQ(value.state(), PackedState::Ab);

    value.set_entity_index(0xffffffu);
    EXPECT_EQ(value.raw_value(), 0xABffffffu);
}

TEST(GeneratedPackedValue, ClearsBooleanWithoutChangingAdjacentFields) {
    auto value{PackedByte::from_raw(0xAD)};
    EXPECT_EQ(value.low(), 5);
    EXPECT_TRUE(value.flag());
    EXPECT_EQ(value.high(), 0xA);

    value.set_flag(false);
    EXPECT_EQ(value.raw_value(), 0xA5);
}

TEST(GeneratedPackedValue, DecodesSignedFieldsAndAcceptsNamedSentinels) {
    constexpr SignedDelta delta{-65'536};
    static_assert(delta.raw_value() == 0x10000u);
    static_assert(delta.delta() == -65'536);

    constexpr SignedTemperature unknown{SignedTemperature::temperature_unknown};
    static_assert(unknown.temperature() == -128);
    static_assert(unknown.is_valid());

    EXPECT_FALSE(SignedTemperature::from_raw(0x9b).is_valid());
}

TEST(GeneratedPackedValue, DefaultsToInvalidAndRejectsInvalidFieldEncodings) {
    constexpr CheckedValue null_value{};
    static_assert(CheckedValue::invalid_value == 0x7fffffffu);
    static_assert(null_value.raw_value() == CheckedValue::invalid_value);
    static_assert(!null_value.is_valid());

    constexpr CheckedValue value{42, DomainState::One};
    static_assert(value.is_valid());
    static_assert(value.serial() == 42u);
    static_assert(value.state() == DomainState::One);

    static_assert(!CheckedValue::is_valid_serial(0x1000000u));
    EXPECT_FALSE(CheckedValue::from_raw(2u << 24).is_valid());
}

TEST(GeneratedEnum, ConvertsNamesAndParsesSerializedValues) {
    constexpr auto value{EPlainFixture::ReadableName};
    EXPECT_EQ(to_string(value), "ReadableName");
    EXPECT_EQ(to_display_string(value), "Readable Name");
    EXPECT_EQ(to_serialized_string(value), "readable_name");

    EXPECT_EQ(try_parse_serialized_e_plain_fixture("readable_name"), value);
    static_assert(!try_parse_serialized_e_plain_fixture("missing"));

    EXPECT_EQ(try_parse_serialized_e_reordered_fixture("later"), EReorderedFixture::Later);
}

TEST(GeneratedEnum, HandlesMissingStringCategoriesAndEscapedLabels) {
    static_assert(!ioj::HasEnumStrings<ENameOnlyFixture, ioj::Serialized>);
    static_assert(to_string(ENameOnlyFixture::First) == "First");

    constexpr auto fallback{to_display_string(EMissingNames::Unnamed)};
    static_assert(fallback == "Unnamed");
    EXPECT_EQ(fallback.data()[fallback.size()], '\0');

    static_assert(to_display_string(EMissingNames::Escaped) == "quote\"\\line\n");
    static_assert(to_serialized_string(EMissingNames::Empty) == "empty");
}

TEST(GeneratedIntegerScalar, InfersStorageAndValidatesDecodedValues) {
    static_assert(std::is_same_v<Health::storage_type, std::uint16_t>);
    static_assert(std::is_same_v<StandardInt::storage_type, std::uint8_t>);
    static_assert(std::is_same_v<RegisteredInt::storage_type, std::uint16_t>);
    static_assert(std::is_signed_v<RegisteredInt::value_type>);
    static_assert(!std::is_convertible_v<int, Health>);

    constexpr Health health{1000};
    static_assert(health.value() == 1000);

    constexpr auto out_of_range{Health::from_canonical_raw(1001)};
    static_assert(out_of_range.raw_value() == 1001);
    static_assert(!out_of_range.is_valid());

    constexpr auto sentinel{DamageReason::from_raw(255)};
    static_assert(sentinel.value() == DamageReason::invalid);
    static_assert(sentinel.is_valid());
    EXPECT_FALSE(DamageReason::from_raw(42).is_valid());

    constexpr auto negative{RegisteredInt::from_raw(0xefd6)};
    static_assert(negative.raw_value() == 0x1d6);
    static_assert(negative.value() == -42);
}

TEST(UnifiedPacked, FormatsDecodedScalarsAndRawRecordStorage) {
    constexpr RegisteredInt negative{-42};
    EXPECT_EQ(std::format("{}", negative), "-42");

    constexpr unified::EntityIndex index{0xabcdef};
    EXPECT_EQ(std::format("{:#x}", index), "0xabcdef");

    constexpr auto record{unified::WideEntityId::from_raw(0xabcd000007123456ULL)};
    EXPECT_EQ(std::format("{:x}", record), "abcd000007123456");
}

TEST(UnifiedPacked, ScalarEqualityAndHashingIgnorePaddingWhileRecordEqualityIncludesIt) {
    constexpr RegisteredInt canonical{-42};
    constexpr auto normalized{RegisteredInt::from_raw(0xefd6)};
    static_assert(canonical == normalized);
    EXPECT_EQ(std::hash<RegisteredInt>{}(canonical), std::hash<RegisteredInt>{}(normalized));

    static_assert(unified::SignedOffset{-1} < unified::SignedOffset{0});

    using unified::WideEntityId;
    constexpr auto record{WideEntityId::from_raw(42)};
    constexpr auto padded{WideEntityId::from_raw(0xabcd00000000002aULL)};
    static_assert(record.index() == padded.index());
    static_assert(record.entity_type() == padded.entity_type());
    static_assert(record != padded);
}

TEST(UnifiedPacked, NestedAccessorsUseLogicalWidthAndPreserveOutsideBits) {
    using unified::EntityId;
    using unified::NestedId;
    using unified::WideEntityId;
    static_assert(sizeof(EntityId) == 4);
    static_assert(sizeof(WideEntityId) == 8);
    static_assert(sizeof(NestedId) == 8);
    static_assert(alignof(NestedId) == alignof(std::uint64_t));
    static_assert(std::is_trivially_copyable_v<NestedId>);
    static_assert(std::is_standard_layout_v<NestedId>);
    constexpr auto nested{NestedId{0x12, WideEntityId{0x345678, 0x9a}}};
    static_assert(nested.raw_value() == 0x9a34567812ULL);
    static_assert(nested.target_index() == 0x345678);
    static_assert(nested.target_entity_type() == 0x9a);
    static_assert(nested.target().raw_value() == 0x9a345678ULL);
    auto value{NestedId::from_raw(0xffffff9a34567812ULL)};
    value.set_target_index(0xabcdef);
    EXPECT_EQ(value.raw_value(), 0xffffff9aabcdef12ULL);
    value.set_target(WideEntityId{0x123456, 0x78});
    EXPECT_EQ(value.raw_value(), 0xfffffe7812345612ULL);

    static_assert(sizeof(unified::PaddedInvalid) == 2);
    static_assert(sizeof(unified::EmbeddedPaddedInvalid) == 2);
    static_assert(!unified::PaddedInvalid{}.is_valid());
    constexpr auto embedded{unified::EmbeddedPaddedInvalid{unified::PaddedInvalid{255}}};
    static_assert(embedded.raw_value() == 255);
    static_assert(embedded.is_valid());
    static_assert(embedded.nested().is_valid());
    auto nested_invalid{unified::EmbeddedPaddedInvalid::from_raw(0)};
    nested_invalid.set_nested(unified::PaddedInvalid{42});
    EXPECT_EQ(nested_invalid.raw_value(), 42);
    EXPECT_TRUE(nested_invalid.is_valid());
}

template <typename T>
concept HasKindSetter = requires(T value) { value.set_kind(value.kind()); };

template <typename T>
concept HasFirstSetter = requires(T value) { value.set_first(value.first()); };

template <typename T>
concept HasEmptyAccessor = requires(T value) { value.none(); };

TEST(UnifiedPacked, NamedCasesSelectTypedPayloadsAndValidateOnlyTheActiveCase) {
    using unified::EntityId;
    using unified::Selection;
    using unified::SelectionKind;
    static_assert(Selection::storage.encoded_bits == 35);
    static_assert(sizeof(Selection) == sizeof(std::uint64_t));
    static_assert(!HasKindSetter<Selection>);
    static_assert(!HasFirstSetter<Selection>);
    static_assert(!HasEmptyAccessor<Selection>);
    constexpr EntityId target{0x123456, 7};
    constexpr auto first{Selection::make_first(target)};
    constexpr auto second{Selection::make_second(target)};
    static_assert(first.kind() == SelectionKind::First && first.first() == target);
    static_assert(second.kind() == SelectionKind::Second && second.second() == target);
    static_assert(first.raw_value() == ((2ULL << 32) | 0x07123456ULL));
    static_assert(second.raw_value() == ((3ULL << 32) | 0x07123456ULL));

    constexpr auto none{Selection::make_none()};
    static_assert(none.raw_value() == 0 && none.is_valid());
    constexpr auto offset{Selection::make_offset(unified::SignedOffset{-7})};
    static_assert(offset.offset().value() == -7 && offset.is_valid());
    static_assert(Selection::make_sample(42).sample_value() == 42);
    static_assert(Selection::make_limited(10).is_valid());
    static_assert(!Selection::from_raw((5ULL << 32) | 11ULL).is_valid());
    static_assert(!Selection::from_raw(1ULL << 32).is_valid());
    static_assert(unified::Flag::make_off().raw_value() == 2);
    static_assert(unified::Flag::make_on().is_valid());
    static_assert(!unified::Flag::from_raw(0).is_valid());
}

TEST(UnifiedPacked, NestedTaggedValuesKeepTheirOwnCaseApiAndLogicalWidth) {
    using unified::NestedSelection;
    using unified::Selection;
    using unified::TaggedEnvelope;
    constexpr auto inner{Selection::make_limited(7)};
    constexpr auto outer{NestedSelection::make_select(inner)};
    static_assert(NestedSelection::storage.encoded_bits == 36);
    static_assert(outer.raw_value() == ((1ULL << 35) | (5ULL << 32) | 7ULL));
    static_assert(outer.select() == inner && outer.is_valid());
    static_assert(NestedSelection::make_empty().is_valid());
    static_assert(!NestedSelection::from_raw((1ULL << 35) | (1ULL << 32)).is_valid());

    constexpr TaggedEnvelope envelope{19, inner};
    static_assert(TaggedEnvelope::storage.encoded_bits == 43);
    static_assert(envelope.raw_value() == ((5ULL << 40) | (7ULL << 8) | 19ULL));
    static_assert(envelope.selection() == inner && envelope.is_valid());
    static_assert(!TaggedEnvelope::from_raw(1ULL << 40).is_valid());
    using unified::LogicalContainer;
    constexpr auto logical{LogicalContainer::make_choice_number(7)};
    static_assert(logical.choice_number() == 7 && logical.is_valid());
    static_assert(logical.raw_value() == ((1U << 10) | (2U << 8) | 7U));
    static_assert(LogicalContainer::make_choice_absent().raw_value() == (1U << 10));
    static_assert(!LogicalContainer::from_raw((1U << 10) | (2U << 8) | 11U).is_valid());
    auto changed{envelope};
    changed.set_selection(Selection::make_none());
    EXPECT_EQ(changed.prefix(), 19);
    EXPECT_EQ(changed.selection(), Selection::make_none());
}

TEST(UnifiedPacked, ArraysUseFlatAccessors) {
    using ioj::packed_lookup_fixture::LookupByte;
    using ioj::packed_lookup_fixture::PackedLookup;
    constexpr PackedLookup lookup{0x12, 0x34};
    static_assert(lookup.raw_value() == 0x3412);
    static_assert(lookup.packed_insert() == 0x12);
    static_assert(lookup.packed_extract() == 0x34);
    auto changed{PackedLookup::from_raw(0xabcd)};
    changed.set_packed_insert(0x56);
    changed.set_packed_extract(0x78);
    EXPECT_EQ(changed.raw_value(), 0x7856);
    EXPECT_EQ(std::format("{:04x}", changed), "7856");
    EXPECT_EQ(std::hash<PackedLookup>{}(changed),
              std::hash<PackedLookup::storage_type>{}(changed.raw_value()));
    constexpr LookupByte byte{42};
    static_assert(byte.value() == 42);
    static_assert(byte.is_valid());
    static_assert(LookupByte::from_raw(255).is_valid());
    EXPECT_EQ(std::format("{}", byte), "42");
    constexpr ioj::packed_lookup_fixture::CustomByte custom{7};
    EXPECT_EQ(std::format("{:04}", custom), "0107");
    EXPECT_EQ(std::hash<ioj::packed_lookup_fixture::CustomByte>{}(custom), 207U);
}

} // namespace
