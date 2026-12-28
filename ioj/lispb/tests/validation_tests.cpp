#include "temporary_project.h"

#include <lispb/compiler.h>
#include <lispb/diagnostics.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <format>
#include <string>
#include <string_view>

namespace lispb {
namespace {

using K = DiagnosticKind;

void expect_rejected(std::string_view source,
                     DiagnosticKind expected_kind,
                     std::string_view detail = {}) {
    SCOPED_TRACE(source);
    test_support::TemporaryProject project{
        "validation", testing::UnitTest::GetInstance()->current_test_info()->name()};
    project.write("input.lispb", source);
    std::filesystem::path const sources[]{
        "input.lispb", IOJ_PROJECT_SOURCE_DIR "/lispb/schema/common-scalars.lispb"};

    Compiler compiler;
    auto const result{compiler.compile(sources, project.path({}))};
    ASSERT_FALSE(result);
    auto const& diagnostics{compiler.diagnostics()};
    auto const message{diagnostics.message(result.error())};
    EXPECT_EQ(diagnostics.kind(result.error()), expected_kind) << message;
    EXPECT_TRUE(message.contains(detail)) << message;
}

TEST(Validation, RejectsDuplicatePropertiesWithDefaultValues) {
    expect_rejected("(enum mode :helpers () :helpers () (value idle))", K::DuplicateProperty);
    expect_rejected(R"(
        (record config (member x bool))
        (export-cpp (header "Config.h" config))
        (export-s7 (readers (s7-type config (field 'x (allow-none false) (allow-none true))))))",
                    K::DuplicateExportOption,
                    "duplicate export option 'allow-none'");
}

TEST(Validation, RequiresEnumArrayTypesAndIntegerCodeValues) {
    expect_rejected("(enum-array values :value bool)", K::MissingRequiredProperty);
    expect_rejected("(enum key :enum-array true (value idle)) (enum-array values :index key)",
                    K::MissingRequiredProperty);
    expect_rejected("(integer-scalar count :bit-width 8u32 (code missing))",
                    K::MissingRequiredProperty);
}

TEST(Validation, RejectsInvalidWidthsAndIntegerDomains) {
    for (auto width : {0, 65, 257}) {
        expect_rejected(std::format("(enum choice :bit-width {}u32 (value first))", width),
                        K::MustBeInTheRangeGot);
    }

    expect_rejected("(integer-scalar index :minimum -1i32 :maximum 10u32)",
                    K::UnsignedDomainContainsANegativeValue);
    expect_rejected("(integer-scalar index :minimum 0u32 :maximum 7u32 :bit-width 3u32 (code "
                    "missing :value 8u32))",
                    K::BitWidthIsSmallerThanTheRequiredBits);
    expect_rejected(
        "(integer-scalar index :bit-width 4u32 (code a :value 0u32) (code a :value 1u32))",
        K::HasDuplicateCode);
    expect_rejected(
        "(integer-scalar index :bit-width 4u32 (code a :value 0u32) (code b :value 0u32))",
        K::HasDuplicateCodeValue);
    expect_rejected("(floating-point half :format ieee754-binary16)", K::UnknownKeyword);
}

TEST(Validation, RejectsIncompatibleNativeMappings) {
    for (
        auto source :
        {R"((integer-scalar index :signed true :minimum 0u32 :maximum 5u32 (code missing :value 2147483648u32))
           (export-cpp (map index "int")))",
         R"((export-cpp (map u7 "int")))",
         R"((export-cpp (map i9 "std::int8_t")))",
         R"((integer-scalar index :bit-width 16u32) (export-cpp (map index "signed int")))",
         R"((integer-scalar index :bit-width 16u32) (export-cpp (map index "std::uint8_t")))",
         R"((integer-scalar index :bit-width 8u32) (export-cpp (map index "float")))",
         R"((floating-point f :format ieee754-binary32) (export-cpp (map f "double")))",
         R"((floating-point f :format ieee754-binary64) (export-cpp (map f "float")))"}) {
        expect_rejected(source, K::ConflictingScalarDescriptionsForCppType);
    }
}

TEST(Validation, RejectsInvalidMappedAlignment) {
    for (auto alignment : {-1, 0, 3}) {
        expect_rejected(
            std::format(R"((record item) (export-cpp (map item "Item" (alignment {}i32))))",
                        alignment),
            K::InvalidMappedAlignment);
    }

    expect_rejected(R"((record item)
        (export-cpp (map item "Item" (alignment 8u32) (alignment 16u32))))",
                    K::DuplicateExportOption,
                    "duplicate export option 'alignment'");
    expect_rejected(R"((integer-scalar item :bit-width 8u32)
        (export-cpp (map item "Item" (alignment 8u32))))",
                    K::InvalidMappedAlignment);
    expect_rejected(R"((packed-record item (member flag bool))
        (export-cpp (map item "Item" (alignment 8u32))))",
                    K::InvalidMappedAlignment);
    expect_rejected(R"((record item (member value u32))
        (export-cpp (map item "Item" (alignment 2u32))))",
                    K::InvalidMappedAlignment,
                    "natural alignment is 4 bytes");
    expect_rejected(R"((record item (member value u7))
        (export-cpp (map u7 "std::uint32_t" (map-header "cstdint"))
                    (map item "Item" (alignment 2u32))))",
                    K::InvalidMappedAlignment,
                    "natural alignment is 4 bytes");
}

TEST(Validation, RejectsInvalidMembersAndConstructors) {
    expect_rejected("(record config (member x bool) (member x bool))", K::RecordHasAmbiguousField);
    expect_rejected("(record config (constructor) (constructor))", K::DuplicateRecordConstructor);
    auto const subset = [](std::string_view names) {
        return std::format("(record config (member x bool) (member y bool) (member z bool) "
                           "(constructor {}))",
                           names);
    };
    expect_rejected(subset(""), K::InvalidConstructorSubsetSize);
    expect_rejected(subset("x y z"), K::InvalidConstructorSubsetSize);
    expect_rejected(subset("missing"), K::UnmatchedConstructorMember, "missing");
    expect_rejected(subset("x x"), K::UnmatchedConstructorMember, "'x'");
    expect_rejected(subset("z y"), K::UnmatchedConstructorMember, "'y'");
    expect_rejected(subset("'all"), K::MustBeTextOrASymbol);
}

TEST(Validation, RejectsInvalidTypeApplications) {
    for (auto call : {"(count)", "(count 1u4 2u4)"}) {
        expect_rejected(std::format("(integer-scalar count :bit-width 4u32) {}", call),
                        K::TypeExpectsOneArgument);
    }
    expect_rejected(
        "(integer-scalar count :bit-width 4u32) (count 1u8)", K::ExpectedKnownValue, "'u4'");
    expect_rejected("(integer-scalar count :minimum 3u32 :maximum 10u32) (count 1u4)",
                    K::IsOutOfRange,
                    "count");
    expect_rejected("(floating-point rate :format ieee754-binary32) (rate 1f64)",
                    K::ExpectedKnownValue,
                    "'f32'");
    expect_rejected("(enum mode (value idle)) (mode 0u8)", K::ExpectedEnumeratorSymbol);
    expect_rejected(R"((enum mode (value idle :serialized-name "off")) (mode 'off))",
                    K::UnknownEnumerator,
                    "off");

    expect_rejected("(record empty) (empty true)", K::InvalidRecordArity);
    expect_rejected(R"(
        (record point (member x i32) (member y i32) (member z i32) (constructor y))
        (point 1i32 2i32))",
                    K::InvalidRecordArity);
    expect_rejected(R"(
        (enum first (value a)) (enum second (value a))
        (record item (member x bool) (member y first) (constructor y))
        (item (second 'a)))",
                    K::ExpectedKnownValue,
                    "'first'");
    expect_rejected("(record inner) (record outer (member x inner)) (outer (inner))",
                    K::IncompatibleOperand);
}

TEST(Validation, ChecksInheritedDefaultsEvenInUnusedRecords) {
    expect_rejected(R"(
        (integer-scalar positive :minimum 1u32 :maximum 15u32)
        (record unused (member x positive)))",
                    K::UnsupportedTypeDefault,
                    "positive");
    expect_rejected(R"(
        (enum mode (value ready :value 1u32))
        (record unused (member x mode)))",
                    K::UnsupportedTypeDefault,
                    "mode");

    test_support::TemporaryProject project{"validation", "overrides"};
    project.write("input.lispb", R"(
        (integer-scalar positive :minimum 1u32 :maximum 15u32)
        (enum mode (value ready :value 1u32))
        (record valid (member x positive :default (positive 1u4))
                      (member y positive :default 'uninitialised)
                      (member state mode :default (mode 'ready))))");
    std::filesystem::path const sources[]{"input.lispb"};
    Compiler compiler;
    auto const result{compiler.compile(sources, project.path({}))};
    ASSERT_TRUE(result) << compiler.diagnostics().message(result.error());
}

TEST(Validation, RejectsInvalidDefaults) {
    expect_rejected("(record outer (member x bool :default (record inner)))",
                    K::UnboundSymbol,
                    "unbound symbol 'record'");
    for (auto value : {"+", "'default", "\"true\"", "#s7{1}s7#", "#cpp{true}cpp#"}) {
        expect_rejected(std::format("(record values (member x bool :default {}))", value),
                        K::ExpectedKnownValue,
                        "'bool'");
    }
    expect_rejected("(define raw #cpp{}cpp#) (record values (member x bool :default raw))",
                    K::ExpectedKnownValue);

    for (auto value : {"1i8", "1u32", "1f32"}) {
        expect_rejected(std::format("(record values (member x i32 :default {}))", value),
                        K::ExpectedKnownValue,
                        "'i32'");
    }

    expect_rejected(R"(
        (define one (+ 1i64 0i64))
        (record values (member x i32 :default one)))",
                    K::ExpectedKnownValue,
                    "'i32'");

    for (auto value : {"1i32", "1f64"}) {
        expect_rejected(std::format("(record values (member x f32 :default {}))", value),
                        K::ExpectedKnownValue,
                        "'f32'");
    }

    expect_rejected("(record values (member x f64 :default 1f32))", K::ExpectedKnownValue, "'f64'");
    expect_rejected(R"(
        (integer-scalar count :minimum 3u32 (code missing :value 0u32) :maximum 10u32)
        (record values (member x count :default 3u4)))",
                    K::ExpectedKnownValue,
                    "count");
}

TEST(Validation, RejectsUnknownTypesDuplicateBindingsAndByValueRecursion) {
    for (auto source : {"(record item (member value missing))",
                        "(table rows (column items missing))",
                        R"((export-cpp (header "A.h" missing)))"}) {
        expect_rejected(source, K::UnboundSymbol, "missing");
    }

    expect_rejected("(define size 4u32) (record item (member value size))", K::ExpectedTypeGot);
    expect_rejected(R"((define add +) (export-cpp (header "A.h" add)))", K::ExpectedTypeGot);
    expect_rejected("(record item) (enum item (value one))", K::DuplicateBinding);
    expect_rejected("(record node (member next node))", K::CyclicDeclaration, "node -> node");
    expect_rejected(
        "(packed-record node (member next node))", K::CyclicDeclaration, "node -> node");
    expect_rejected("(record first (member next second)) (record second (member next first))",
                    K::CyclicDeclaration,
                    "first -> second -> first");
}

TEST(Validation, RejectsInvalidEnumDomainsAndIndices) {
    expect_rejected("(enum mode)", K::MustHaveValues);
    expect_rejected(
        "(enum mode (value low :value -1i32) (value high :value 9223372036854775808u64))",
        K::EnumDomainOverflow);
    expect_rejected("(enum mode (value last :value 18446744073709551615u64) (value overflow))",
                    K::ImplicitEnumeratorOverflow);
    expect_rejected("(enum mode :bit-width 3u32 (value low :value -1i32) (value high :value 7u32))",
                    K::InsufficientEnumBitWidth);
    expect_rejected("(enum mode :enum-array true (value first) (value second :value 2u32))",
                    K::EnumArrayEnumValueMustHaveTheZeroBasedContiguous);
    expect_rejected("(enum key (value idle)) (enum-array values :index key :value bool)",
                    K::IndexMustBeAnEnumWithEnumArrayTrue);
}

TEST(Validation, RejectsInvalidHelpersAndAmbiguousEnumStrings) {
    expect_rejected("(enum mode :helpers (traits traits) (value idle))",
                    K::HasAnInvalidOrDuplicateHelper);
    expect_rejected("(enum mode :helpers (formatter) (value idle))",
                    K::EnumFormatterRequiresTheToStringHelper);
    expect_rejected("(enum mode :helpers (to-string) (value idle) (value alias :value 0u32))",
                    K::EnumStringConversionsRequireKnownUniqueCodes);
    for (auto helper : {"to-serialized-string", "try-parse-serialized"}) {
        expect_rejected(std::format("(enum mode :helpers ({}) (value idle))", helper),
                        K::ValueRequiresASerializedName);
    }

    expect_rejected(R"((enum mode :helpers (try-parse-serialized)
        (value idle :serialized-name "idle") (value other :serialized-name "idle")))",
                    K::ContainsDuplicateName);
}

TEST(Validation, RejectsInvalidEnumGroups) {
    expect_rejected("(enum mode (value one :groups (a a)))", K::ContainsDuplicateName);
    expect_rejected("(enum mode (value one :groups (a)) (value alias :value 0u32))",
                    K::AliasesWithTheSameNumericValueMustHaveIdenticalGroups);
    expect_rejected("(enum mode :contiguous-groups (missing) (value one :groups (a)))",
                    K::IsUnknown);
    expect_rejected(R"((enum mode :contiguous-groups (a)
        (value one :groups (a)) (value other) (value two :groups (a))))",
                    K::HasAGapInItsNumericValues);
}

TEST(Validation, RequiresOneTagAndUniqueNonnegativeCaseCodes) {
    expect_rejected("(tagged-union r (case a))", K::ExpectedForm);
    expect_rejected("(tagged-union r (case a) (tag))", K::PositionalCount);
    expect_rejected("(tagged-union r (tag BadName) (case a))", K::InvalidLogicalIdentifier);
    expect_rejected("(tagged-union r (tag kind) (tag other) (case a))",
                    K::TaggedUnionHasMoreThanOneTag);
    for (auto cases : {"(case a :value -1i32)", "(case a) (case b :value 0u32)"}) {
        expect_rejected(std::format("(tagged-union r (tag kind) {})", cases),
                        K::TaggedUnionNeedsUniqueNonnegativeNumericTagCodes);
    }
}

TEST(Validation, RejectsInvalidPackedEncodings) {
    expect_rejected("(tagged-union sample (tag kind) (case reading f64))",
                    K::TaggedUnionDiscriminatorAndPayloadExceedTheEncoding);
    expect_rejected("(tagged-union action (tag kind) (case move u64))",
                    K::TaggedUnionDiscriminatorAndPayloadExceedTheEncoding);
    expect_rejected(R"(
        (packed-record pair (member left u64) (member right u64))
        (export-cpp (header "Pair.h" pair)))",
                    K::PackedCppOwnersRequireAnEncodingBetween1And64);
    expect_rejected(R"(
        (enum direction (value reverse :value -1i32) (value forward :value 1u32))
        (packed-record payload (member direction direction))
        (tagged-union action (tag action-kind) (case move payload))
        (export-cpp (header "Action.h" action)))",
                    K::PackedEnumMembersRequireAnUnsignedEncoding);
    expect_rejected(R"(
        (packed-record counts :invalid-value 256u32 (member count u8))
        (export-cpp (header "Counts.h" counts)))",
                    K::InvalidValueExceedsTheOwningStorage);
}

TEST(Validation, RejectsInvalidTableColumnsAndNestedCycles) {
    expect_rejected(R"((table rows) (export-cpp (header "Rows.h" rows)))", K::TableMustHaveColumns);
    expect_rejected("(table rows (column x bool) (column x bool))", K::ContainsDuplicateName);
    expect_rejected("(table rows (column nested child)) (table child (column cycle rows))",
                    K::CyclicDeclaration,
                    "rows -> child -> rows");
    expect_rejected(R"(
        (table child (column small bool))
        (table rows (column nested-small bool) (column nested child)))",
                    K::SingleAllocationFlattenedLeafNameCollision);
}

TEST(Validation, ReportsUnsupportedPhysicalMemberAtFlattenedColumn) {
    expect_rejected(R"(
        (table values (column flags bool))
        (record item (member storage values :default 'uninitialised))
        (table group (column items item))
        (table rows (column nested group))
        (export-cpp (header "Rows.h" rows item values)))",
                    K::UnsupportedPhysicalLayout,
                    "table 'rows' column 'nested_items' ('values' is a table");
}

auto doubled_record_table(int exponent) -> std::string {
    std::string source{"(record block0 (member byte bool))\n"};
    std::string declarations{"block0"};
    for (int i{1}; i <= exponent; ++i) {
        source += std::format(
            "(record block{0} (member left block{1}) (member right block{1}))\n", i, i - 1);
        declarations += std::format(" block{}", i);
    }

    source += std::format(R"(
        (table rows (column flag bool) (column blocks block{}))
        (export-cpp (header "Rows.h" rows {})))",
                          exponent,
                          declarations);
    return source;
}

TEST(Validation, RejectsUnrepresentablePhysicalLayout) {
    expect_rejected(doubled_record_table(64),
                    K::UnsupportedPhysicalLayout,
                    "'block64' has an unrepresentable member extent");
}

TEST(Validation, RejectsElementsOutsideTheFixedColumnLayout) {
    expect_rejected(doubled_record_table(31),
                    K::InvalidTableLayout,
                    "column 'blocks' ('block31' does not fit in the staggered column region");
    expect_rejected(R"(
        (record aligned256 (member flag bool))
        (table rows (column values aligned256))
        (export-cpp (map aligned256 "Aligned256" (alignment 256u32)) (header "Rows.h" rows)))",
                    K::InvalidTableLayout,
                    "'aligned256' requires unsupported alignment of 256 bytes");
}

TEST(Validation, RejectsMoreThan1024FlattenedColumns) {
    std::string source{"(table group0 (column flag bool))\n"};
    for (int i{1}; i <= 10; ++i) {
        source += std::format(
            "(table group{0} (column left group{1}) (column right group{1}))\n", i, i - 1);
    }

    source += R"(
        (table rows (column nested group10) (column extra bool))
        (export-cpp (header "Rows.h" rows)))";
    expect_rejected(source,
                    K::InvalidTableLayout,
                    "table 'rows' column 'extra' (more than 1024 physical columns)");
}

TEST(Validation, RejectsTableOperationAndStorageCollisions) {
    for (auto column : {"reset",
                        "size",
                        "capacity",
                        "max-size",
                        "reserve",
                        "resize-uninitialised",
                        "commitment-unit",
                        "column-reservation",
                        "column-stride",
                        "reservation-size",
                        "initialise-storage",
                        "take-storage",
                        "unchecked-add-uninitialised",
                        "unchecked-grow",
                        "unchecked-remove-at-swap",
                        "unchecked-resize",
                        "base"}) {
        expect_rejected(
            std::format(R"((table rows (column {} bool)) (export-cpp (header "Rows.h" rows)))",
                        column),
            K::CollidesWithGeneratedApi);
    }

    expect_rejected(R"(
        (table child (column grow bool))
        (table rows (column unchecked child))
        (export-cpp (header "Rows.h" child rows)))",
                    K::CollidesWithGeneratedApi);
}

TEST(Validation, AcceptsFormerTableNamespaceAndStorageNames) {
    test_support::TemporaryProject project{"validation", "table-names"};
    project.write("input.lispb", R"(
        (table child (column rows bool) (column growth-rows bool))
        (table class (column resolve bool) (column validate bool) (column sort bool)
                     (column column-count bool) (column capacity-blocks bool) (column growth child)
                     (column commit-column bool) (column column-extent bool)
                     (column column-padding bool) (column max-padding bool) (column max-bytes bool)
                     (column max-rows bool) (column reservation-fits bool)
                     (column append bool) (column append-view bool) (column append-rows bool)
                     (column unchecked-append bool) (column unchecked-add-defaulted bool)
                     (column num bool) (column add bool) (column base child))
        (export-cpp (header "Rows.h" child class)))");
    std::filesystem::path const sources[]{"input.lispb"};
    Compiler compiler;
    auto const result{compiler.compile(sources, project.path({}))};
    ASSERT_TRUE(result) << compiler.diagnostics().message(result.error());
}

TEST(Validation, RejectsConflictingCppExports) {
    expect_rejected(R"((export-cpp (header "Code.h" u7)))", K::InvalidExport, "'u7'");
    expect_rejected(R"(
        (record first) (record second)
        (export-cpp (header "Values.h" first) (header "values.h" second)))",
                    K::DuplicateGeneratedOutputPath);
    expect_rejected(R"(
        (table item2 (column values bool)) (enum item-2 (value one))
        (export-cpp (header "Mixed.h" item2 item-2)))",
                    K::GeneratedCppNameCollisionInModule);
    expect_rejected(R"(
        (record config :generate-member-names true (member member-names bool))
        (export-cpp (header "Records.h" config)))",
                    K::GeneratedMemberNamesConflictsWithMemberName);
}

TEST(Validation, RequiresOwnersForAccessorEnums) {
    expect_rejected(R"(
        (enum key (value first))
        (packed-record flags (member ready bool :enum-accessor (key first)))
        (export-cpp (header "Fields.h" flags)))",
                    K::MissingCppOwner);
}

TEST(Validation, RejectsUnknownAndAliasedAccessorKeys) {
    expect_rejected(R"(
        (enum key (value first))
        (packed-record flags (member ready bool :enum-accessor (key missing))))",
                    K::UnknownAccessorEnumerator);
    expect_rejected(R"(
        (enum key (value first :value -3i32) (value alias :value -3i32))
        (packed-record flags (member a bool :enum-accessor (key first))
                             (member b bool :enum-accessor (key alias))))",
                    K::DuplicateEnumAccessorKey);
}

TEST(Validation, RequiresS7ExportGroups) {
    expect_rejected("(record config) (export-s7 config)",
                    K::IncompatibleOperand,
                    "incompatible operand type for export-s7");
    expect_rejected("(export-s7 (form 'positional))",
                    K::IncompatibleOperand,
                    "incompatible operand form for export-s7");
}

TEST(Validation, RejectsInvalidS7Fields) {
    expect_rejected(R"(
        (record config (member x bool))
        (export-cpp (header "Config.h" config))
        (export-s7 (readers (s7-type config (field 'missing (allow-none true))))))",
                    K::InvalidS7FieldName);
    expect_rejected(R"(
        (enum mapping :enum-array true (value first :serialized-name "second") (value second))
        (enum-array bindings :index mapping :value bool)
        (export-cpp (header "Inputs.h" bindings mapping))
        (export-s7 (constructors "constructors.scm" bindings)))",
                    K::DuplicateS7FieldName);
}

}
}
