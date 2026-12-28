#include "Mixed.h"
#include "PackedEnums.h"
#include "PackedValues.h"
#include "PlainEnums.h"
#include "Records.h"
#include "ScalarValues.h"
#include "UnifiedPacked.h"
#include <ioj/enum_strings.h>

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <format>
#include <functional>
#include <limits>
#include <type_traits>

namespace {

using namespace codegen_compile_fixture;

TEST(GeneratedRecords, PreserveAggregateDefaultsAndComparisons) {
    static_assert(std::is_aggregate_v<mixed::ValueDefaults>);
    static_assert(std::is_trivially_default_constructible_v<mixed::Uninitialized>);
    static_assert(!std::is_trivially_default_constructible_v<mixed::ValueDefaults>);

    constexpr mixed::Constructed values{};
    EXPECT_EQ(values.inherited, (mixed::ValueDefaults{0, 7, 0}));
    EXPECT_EQ(values.empty, values.inherited);
    EXPECT_EQ(values.full, (mixed::ValueDefaults{1, 2, 3}));
    EXPECT_EQ(values.subset, (mixed::ValueDefaults{4, 7, 5}));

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

TEST(GeneratedPackedValue, PreservesFloatingPointBitsInRecordsAndUnionPayloads) {
    static_assert(PackedFloat::storage.encoded_bits == 34 && PackedFloat::value_layout.offset == 1);
    constexpr PackedFloat positive{true, 0.0f, true};
    constexpr PackedFloat negative{true, -0.0f, true};
    static_assert(negative.raw_value() == 0x3'0000'0001ULL);
    static_assert(std::bit_cast<std::uint32_t>(negative.value()) == 0x80000000u);
    static_assert(positive != negative && positive < negative);

    auto changed{negative};
    changed.set_value(std::numeric_limits<float>::infinity());
    EXPECT_EQ(changed.raw_value(), 0x2'ff00'0001ULL);

    constexpr std::uint64_t nan_bits{0x7ff8'0000'0000'1234ULL};
    constexpr PackedDouble wide{std::bit_cast<double>(nan_bits)};
    static_assert(PackedDouble::storage.encoded_bits == 64 && wide.raw_value() == nan_bits);
    static_assert(std::bit_cast<std::uint64_t>(wide.value()) == nan_bits);

    constexpr auto sample{PackedSample::make_reading(-1.5f)};
    static_assert(PackedSample::storage.encoded_bits == 33 &&
                  sample.raw_value() == 0x1'bfc0'0000ULL);
    static_assert(sample.is_valid() && sample.kind() == SampleKind::Reading);
    static_assert(std::bit_cast<std::uint32_t>(sample.reading()) == 0xbfc00000u);
}

TEST(GeneratedPackedValue, DecodesSignedFieldsAndAcceptsNamedSentinels) {
    constexpr SignedDelta delta{-65'536};
    static_assert(delta.raw_value() == 0x10000u);
    static_assert(delta.delta() == -65'536);

    constexpr SignedTemperature unknown{SignedTemperature::temperature_unknown};
    static_assert(unknown.temperature() == -128);
    static_assert(unknown.is_valid());

    constexpr auto below_minimum{SignedTemperature::from_raw(0x9b)}; // -101
    EXPECT_FALSE(below_minimum.is_valid());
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
    using unified::NestedId;
    using unified::WideEntityId;

    static_assert(WideEntityId::storage.encoded_bits == 33);
    static_assert(NestedId::storage.encoded_bits == 41);
    static_assert(NestedId::target_layout.offset == 8);

    constexpr WideEntityId target{0x345678, 0x19a};
    constexpr NestedId nested{0x12, target};
    static_assert(nested.raw_value() == 0x19a34567812ULL);
    static_assert(nested.target() == target);
    static_assert(nested.target_index() == 0x345678);
    static_assert(nested.target_entity_type() == 0x19a);

    auto value{NestedId::from_raw(0xffffff9a34567812ULL)};
    value.set_target_index(0xabcdef);
    EXPECT_EQ(value.raw_value(), 0xffffff9aabcdef12ULL);
}

template <typename T>
concept HasKindSetter = requires(T value) { value.set_kind(value.kind()); };

template <typename T>
concept HasFirstSetter = requires(T value) { value.set_first(value.first()); };

TEST(UnifiedPacked, TaggedUnionsRequireCanonicalPayloads) {
    using unified::EntityId;
    using unified::LogicalContainer;
    using unified::NestedSelection;
    using unified::Selection;
    using unified::SelectionKind;

    static_assert(!HasKindSetter<Selection> && !HasFirstSetter<Selection>);

    constexpr EntityId target{0x123456, 7};
    constexpr auto first{Selection::make_first(target)};
    static_assert(first.kind() == SelectionKind::First && first.first() == target);
    static_assert(first.raw_value() == ((2ULL << 32) | 0x07123456ULL));

    // The low byte (0x56) would be invalid for the inactive limited case.
    static_assert(first.is_valid());

    constexpr auto none{Selection::make_none()};
    static_assert(none.raw_value() == 0 && none.is_valid());
    static_assert(!Selection::from_raw(none.raw_value() | 1ULL).is_valid());

    constexpr auto invalid_tag{Selection::from_raw(1ULL << 32)};
    static_assert(!invalid_tag.is_valid());

    constexpr auto limited{Selection::make_limited(10)};
    static_assert(limited.is_valid());

    constexpr auto noncanonical_bits{limited.raw_value() | (1ULL << 8)};
    constexpr auto noncanonical{Selection::from_raw(noncanonical_bits)};
    static_assert(noncanonical.raw_value() == noncanonical_bits);
    static_assert(!noncanonical.is_valid() &&
                  !Selection::from_raw(limited.raw_value() | (1ULL << 31)).is_valid());
    static_assert(Selection::from_raw(limited.raw_value() | (1ULL << 35)).is_valid());

    constexpr auto invalid_payload{Selection::from_raw((5ULL << 32) | 11ULL)};
    static_assert(!invalid_payload.is_valid());

    constexpr auto inner{Selection::make_limited(7)};
    constexpr auto outer{NestedSelection::make_select(inner)};
    static_assert(NestedSelection::storage.encoded_bits == 36 &&
                  outer.raw_value() == ((1ULL << 35) | (5ULL << 32) | 7ULL));
    static_assert(outer.select() == inner && outer.is_valid());

    constexpr auto invalid_inner{NestedSelection::from_raw((1ULL << 35) | (1ULL << 32))};
    constexpr auto noncanonical_inner{NestedSelection::from_raw(outer.raw_value() | (1ULL << 8))};
    static_assert(!invalid_inner.is_valid() && !noncanonical_inner.is_valid());

    constexpr auto absent{LogicalContainer::make_choice_absent()};
    static_assert(absent.is_valid() &&
                  !LogicalContainer::from_raw(absent.raw_value() | 1u).is_valid());
}

} // namespace
