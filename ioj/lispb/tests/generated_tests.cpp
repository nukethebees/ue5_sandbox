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

TEST(GeneratedScalar, UsesInferredStorageAndTypedValues) {
    static_assert(std::is_same_v<Health::storage_type, std::uint16_t>);
    static_assert(std::is_same_v<RegisteredInt::storage_type, std::uint16_t>);
    static_assert(std::is_same_v<StandardInt::storage_type, std::uint8_t>);
    static_assert(std::is_signed_v<RegisteredInt::value_type>);
    static_assert(std::is_trivially_copyable_v<Health>);
    static_assert(!std::is_convertible_v<int, Health>);
    Health const health{1000};
    EXPECT_EQ(health.value(), 1000);
    EXPECT_EQ(RegisteredInt{-100}.value(), -100);
    EXPECT_EQ(StandardInt{100}.value(), 100);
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

TEST(GeneratedEnum, ValuesAndConversions) {
    static_assert(ioj::enum_count<EPlainFixture>() == 2);
    static_assert(ioj::EnumArray<float, EPlainFixture>::size() == 2);

    ioj::EnumArray<float, EPlainFixture> radii;
    radii[EPlainFixture::First] = 100.0f;
    radii[EPlainFixture::ReadableName] = 200.0f;
    EXPECT_EQ(radii[EPlainFixture::First], 100.0f);
    EXPECT_EQ(std::as_const(radii)[EPlainFixture::ReadableName], 200.0f);

    EXPECT_EQ(to_string(EPlainFixture::First), "First");
    EXPECT_EQ(to_string(EPlainFixture::ReadableName), "ReadableName");
    EXPECT_EQ(to_display_string(EPlainFixture::ReadableName), "Readable Name");
    EXPECT_EQ(to_display_string(EPlainFixture::First), "First");
    EXPECT_EQ(to_serialized_string(EPlainFixture::ReadableName), "readable_name");
    EXPECT_EQ(try_parse_serialized_e_plain_fixture("readable_name"), EPlainFixture::ReadableName);
    EXPECT_FALSE(try_parse_serialized_e_plain_fixture("missing"));
    static_assert(!try_parse_serialized_e_plain_fixture("missing"));
    EXPECT_EQ(try_parse_serialized_e_name_only_fixture("second"), ENameOnlyFixture::Second);
    EXPECT_EQ(try_parse_serialized_e_reordered_fixture("first"), EReorderedFixture::First);
    EXPECT_EQ(try_parse_serialized_e_reordered_fixture("later"), EReorderedFixture::Later);
    EXPECT_FALSE(try_parse_serialized_e_reordered_fixture("missing"));
}

TEST(GeneratedEnum, PackedStringsPreserveCategoriesLayoutsAndTerminators) {
    using ioj::Display;
    using ioj::enum_string;
    using ioj::Name;
    using ioj::Serialized;
    static_assert(enum_string<Name>(EPlainFixture::First) == "First");
    static_assert(enum_string<Display>(EPlainFixture::ReadableName) == "Readable Name");
    static_assert(enum_string<Serialized>(EPlainFixture::ReadableName) == "readable_name");
    static_assert(noexcept(enum_string<Name>(EPlainFixture::First)));
    static_assert(!ioj::HasEnumStrings<int, Name>);
    static_assert(!ioj::HasEnumStrings<ENameOnlyFixture, Serialized>);
    static_assert(to_string(ENameOnlyFixture::First) == "First");
    static_assert(to_string(EReorderedFixture::Later) == "Later");
    static_assert(to_string(EReorderedFixture::Second) == "Second");
    static_assert(to_display_string(EMissingNames::Unnamed) == "Unnamed");
    static_assert(to_serialized_string(EMissingNames::Empty) == "empty");
    static_assert(to_display_string(EMissingNames::Escaped) == "quote\"\\line\n");
    static_assert(to_serialized_string(EMissingNames::Escaped) == "2digits");

    for (auto const value :
         {EMissingNames::Unnamed, EMissingNames::Empty, EMissingNames::Escaped}) {
        for (auto const text :
             {to_string(value), to_display_string(value), to_serialized_string(value)}) {
            auto const* terminator{text.data() + text.size()};
            EXPECT_EQ(*terminator, '\0');
        }
    }
    auto const& table{ioj::enum_strings<EPlainFixture, Name>};
    EXPECT_EQ(to_string(EPlainFixture::First).data(), table.data);
    EXPECT_EQ(to_string(EPlainFixture::ReadableName).data(), table.data + table.offsets[1]);
}

TEST(GeneratedEnum, PackedStringsShareLookupAcrossCharacterAndOffsetTypes) {
    enum class Value : std::uint8_t { First, Second };
    constexpr ioj::PackedStrings utf16{u"\U0001f680\0second",
                                       std::array<std::uint16_t, 3>{0, 3, 10}};
    constexpr ioj::PackedStrings utf32{U"\U0001f680\0second",
                                       std::array<std::uint32_t, 3>{0, 2, 9}};
    static_assert(utf16(Value::First) == u"\U0001f680");
    static_assert(utf32(Value::First) == U"\U0001f680");
    static_assert(utf16(Value::Second) == u"second");
    static_assert(utf32(Value::Second) == U"second");
    auto const first{utf16(Value::First)};
    auto const second{utf32(Value::Second)};
    auto const* first_terminator{first.data() + first.size()};
    auto const* second_terminator{second.data() + second.size()};
    EXPECT_EQ(*first_terminator, u'\0');
    EXPECT_EQ(*second_terminator, U'\0');
}

TEST(GeneratedIntegerScalar, PreservesRawSentinelsWithoutImplicitConversions) {
    constexpr auto invalid{DamageReason::from_raw(255)};
    static_assert(invalid.raw_value() == 255);
    static_assert(invalid.value() == 255);
    EXPECT_TRUE(invalid.is_valid());
    EXPECT_FALSE(DamageReason::from_raw(42).is_valid());
    EXPECT_TRUE(DamageReason{1}.is_valid());
    constexpr auto canonical_invalid{Health::from_canonical_raw(1001)};
    static_assert(canonical_invalid.raw_value() == 1001);
    static_assert(!canonical_invalid.is_valid());
    static_assert(DamageReason::from_canonical_raw(255) == invalid);
    static_assert(noexcept(Health::from_canonical_raw(1001)));
}

TEST(GeneratedIntegerScalar, FormatsDecodedNumbersWithStandardNumericSpecifications) {
    constexpr RegisteredInt negative{-42};
    EXPECT_EQ(std::format("{}", negative), "-42");
    EXPECT_EQ(std::format("{:+06d}", negative), "-00042");
    EXPECT_EQ(std::format("{:>6}", negative), "   -42");
    EXPECT_EQ(std::format("{:#x}", unified::EntityIndex{0xabcdef}), "0xabcdef");
    EXPECT_EQ(std::format("{}", DamageCode{7}), "7");
    EXPECT_EQ(std::format("{:08b}", DamageReason::from_raw(255)), "11111111");
    EXPECT_EQ(std::format(L"{:04X}", DamageReason::from_raw(255)), L"00FF");
    EXPECT_EQ(std::format(L"{:+06d}", negative), L"-00042");
    EXPECT_EQ(std::format("{}", RegisteredInt::from_raw(0xefd6)), "-42");
    EXPECT_EQ(std::format("{}", Health::from_raw(1001)), "1001");
}

TEST(GeneratedIntegerScalar, HashesCanonicalRawValuesConsistentlyWithEquality) {
    static_assert(ioj::PackedInteger<RegisteredInt>);
    static_assert(std::same_as<RegisteredInt::packed_integer_tag, ioj::packed::ScalarTag>);
    constexpr RegisteredInt canonical{-42};
    constexpr auto normalized{RegisteredInt::from_raw(0xefd6)};
    static_assert(canonical == normalized);
    static_assert(canonical.raw_value() == normalized.raw_value());
    static_assert(normalized.raw_value() == 0x1d6);
    static_assert(noexcept(std::hash<RegisteredInt>{}(canonical)));
    EXPECT_EQ(std::hash<RegisteredInt>{}(canonical),
              std::hash<RegisteredInt::storage_type>{}(canonical.raw_value()));
    EXPECT_EQ(std::hash<RegisteredInt>{}(canonical), std::hash<RegisteredInt>{}(normalized));
    std::unordered_set<RegisteredInt> values{canonical, normalized, RegisteredInt{-41}};
    EXPECT_EQ(values.size(), 2U);
    EXPECT_TRUE(values.contains(RegisteredInt::from_raw(0x55d6)));
    EXPECT_EQ(std::hash<DamageReason>{}(DamageReason::from_raw(255)),
              std::hash<DamageReason::storage_type>{}(255));
    constexpr unified::EntityIndex index{42};
    constexpr auto normalized_index{unified::EntityIndex::from_raw(0xff00002a)};
    static_assert(index == normalized_index);
    static_assert(normalized_index.raw_value() == 42);
    static_assert((index <=> normalized_index) == std::strong_ordering::equal);
    EXPECT_EQ(std::hash<unified::EntityIndex>{}(index),
              std::hash<unified::EntityIndex>{}(normalized_index));
    static_assert(unified::SignedOffset{-32768} < unified::SignedOffset{32767});
    static_assert(unified::SignedOffset{-1} < unified::SignedOffset{0});
    static_assert(DamageReason{0} < DamageReason::from_raw(255));
}

TEST(UnifiedPacked, SharedValidationHelpersRetainRangeAndEncodingBoundaries) {
    static_assert(Health::is_valid_value(0));
    static_assert(Health::is_valid_value(1000));
    static_assert(!Health::is_valid_value(1001));
    static_assert(RegisteredInt::is_valid_value(-100));
    static_assert(RegisteredInt::is_valid_value(100));
    static_assert(!RegisteredInt::is_valid_value(-101));
    static_assert(!RegisteredInt::is_valid_value(101));
    static_assert(CheckedValue::is_valid_serial(0xffffff));
    static_assert(!CheckedValue::is_valid_serial(0x1000000));
    static_assert(SignedTemperature::is_valid_temperature(-128));
    static_assert(SignedTemperature::is_valid_temperature(-100));
    static_assert(SignedTemperature::is_valid_temperature(100));
    static_assert(!SignedTemperature::is_valid_temperature(-101));
    static_assert(!SignedTemperature::is_valid_temperature(101));
    static_assert(unified::EntityIndex::is_valid_value(0xffffff));
    static_assert(!unified::EntityIndex::is_valid_value(0x1000000));
    static_assert(unified::EntityId::is_valid_index(0xffffff));
    static_assert(!unified::EntityId::is_valid_index(0x1000000));
    static_assert(unified::EntityId::from_raw(0xffffffff).is_valid());
    static_assert(!Health::from_raw(1001).is_valid());
}

TEST(UnifiedPacked, ExposesCompileTimeEncodingStorageDomainsAndDefaults) {
    static_assert(unified::EntityIndex::storage.encoded_bits == 24);
    static_assert(unified::EntityIndex::storage.storage_bits == 32);
    static_assert(unified::EntityIndex::value_layout.range.min == 0);
    static_assert(unified::EntityIndex::value_layout.range.max == 0xffffff);
    static_assert(unified::EntityIndex::value_layout.offset == 0);
    static_assert(unified::EntityIndex::value_layout.bits == 24);
    static_assert(unified::EntityIndex::value_layout.mask == 0xffffff);
    static_assert(RegisteredInt::value_layout.range.min == -100);
    static_assert(RegisteredInt::value_layout.range.max == 100);
    static_assert(Health::value_layout.range.min == 0);
    static_assert(Health::value_layout.range.max == 1000);
    static_assert(unified::WideEntityId::storage.encoded_bits == 33);
    static_assert(unified::WideEntityId::storage.storage_bits == 64);
    static_assert(unified::NestedId::storage.encoded_bits == 41);
    static_assert(unified::NestedId::target_layout.offset == 8);
    static_assert(unified::NestedId::target_layout.bits == 33);
    static_assert(unified::NestedId::target_layout.mask == 0x1ffffffff00ULL);
    static_assert(unified::NestedId::target_index_layout.range.min == 0);
    static_assert(unified::NestedId::target_index_layout.range.max == 0xffffff);
    static_assert(unified::NestedId::target_index_layout.offset == 8);
    static_assert(CheckedValue::storage.default_raw_value == CheckedValue::invalid_value);
    static_assert(CheckedValue{}.raw_value() == CheckedValue::invalid_value);
    static_assert(CheckedValue::from_raw(0).raw_value() == 0);
    static_assert(CheckedValue::from_raw(CheckedValue::invalid_value).raw_value() ==
                  CheckedValue::invalid_value);
}

TEST(UnifiedPacked, FormatsRecordRawStorageIncludingUnusedBits) {
    constexpr auto value{unified::WideEntityId::from_raw(0xabcd000007123456ULL)};
    EXPECT_EQ(std::format("{:016x}", value), "abcd000007123456");
    EXPECT_EQ(std::format(L"{:#018X}", value), L"0XABCD000007123456");
    EXPECT_EQ(std::format("{}", unified::EntityId{42, 0}), "42");
}

TEST(UnifiedPacked, HashesEveryStorageBitConsistentlyWithRawEquality) {
    using unified::WideEntityId;
    static_assert(ioj::PackedInteger<WideEntityId>);
    static_assert(std::same_as<WideEntityId::packed_integer_tag, ioj::packed::IntegerTag>);
    constexpr auto canonical{WideEntityId::from_raw(42)};
    constexpr auto padded{WideEntityId::from_raw(0xabcd00000000002aULL)};
    static_assert(WideEntityId::from_canonical_raw(0xabcd00000000002aULL) == padded);
    static_assert(canonical.index() == padded.index());
    static_assert(canonical.entity_type() == padded.entity_type());
    static_assert(canonical != padded);
    static_assert(noexcept(std::hash<WideEntityId>{}(canonical)));
    EXPECT_EQ(std::hash<WideEntityId>{}(canonical),
              std::hash<WideEntityId::storage_type>{}(canonical.raw_value()));
    EXPECT_EQ(std::hash<WideEntityId>{}(padded),
              std::hash<WideEntityId::storage_type>{}(padded.raw_value()));
    std::unordered_set<WideEntityId> values{canonical, padded, WideEntityId::from_raw(42)};
    EXPECT_EQ(values.size(), 2U);
    EXPECT_TRUE(values.contains(padded));
}

TEST(UnifiedPacked, ScalarWidthsDomainsAndSignedValuesAreIndependentOfStorage) {
    using unified::EntityIndex;
    using unified::SignedOffset;
    static_assert(sizeof(EntityIndex) == 4);
    static_assert(std::is_same_v<EntityIndex::storage_type, std::uint32_t>);
    static_assert(std::is_same_v<EntityIndex::value_type, std::uint32_t>);
    static_assert(std::is_trivially_copyable_v<EntityIndex>);
    static_assert(std::is_standard_layout_v<EntityIndex>);
    constexpr EntityIndex index{0xabcdef};
    static_assert(index.value() == 0xabcdef);
    static_assert(index.raw_value() == 0xabcdef);
    static_assert(EntityIndex::from_raw(0xffabcdef).raw_value() == 0xabcdef);
    static_assert(EntityIndex::from_canonical_raw(0xabcdef) == index);
    constexpr auto changed{[] {
        auto value{EntityIndex::from_raw(0xffffffff)};
        value.set_value(42);
        return value;
    }()};
    static_assert(changed.value() == 42 && changed.raw_value() == 42);
    constexpr auto signed_changed{[] {
        RegisteredInt value{};
        value.set_value(-1);
        return value;
    }()};
    static_assert(signed_changed.value() == -1 && signed_changed.raw_value() == 0x1ff);
    constexpr SignedOffset negative{-123};
    static_assert(negative.value() == -123);
    static_assert(SignedOffset{-123} < SignedOffset{1});
    EXPECT_TRUE(EntityIndex::from_raw(0xffffffff).is_valid());
    EXPECT_EQ(EntityIndex::from_raw(0xffffffff).value(), 0xffffffU);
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
