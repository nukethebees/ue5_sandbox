#include "test_context.h"
#include "test_utilities.h"
#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/schema_initializer.h>
#include <lispb/signed_magnitude.h>
#include <lispb/text_artifact.h>
#include <lispb/type_graph.h>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif

namespace lispb::cpp {
namespace {

void expect_rejected(std::string_view source) {
    SCOPED_TRACE(source);
    TestContext ctx;
    auto const graph{analyze_source(ctx, source)};
    EXPECT_FALSE(graph && lower_graph(ctx, *graph));
}

void expect_invalid_export(std::string_view source) {
    SCOPED_TRACE(source);
    TestContext ctx;
    auto const graph{analyze_ok(ctx, source)};
    auto const result{check_export(ctx, graph)};
    ASSERT_FALSE(result);
    EXPECT_NE(ctx.diagnostics.kind(result.error()), DiagnosticKind::Success);
}

TEST(Validation, RejectsInvalidWidthsBeforeNarrowing) {
    for (auto width : {0, 65, 257}) {
        TestContext ctx;
        auto const parsed{analyze_source(
            ctx,
            std::format(
                R"((enum choice :bit-width {} (value first)) (export-cpp (header "Widths.h" choice)))",
                width))};
        ASSERT_FALSE(parsed);
        EXPECT_EQ(ctx.diagnostics.kind(parsed.error()), DiagnosticKind::MustBeInTheRangeGot);
    }
    for (auto width : {1, 64}) {
        TestContext ctx;
        auto const analyzed{analyze_ok(
            ctx, std::format(R"((integer-scalar index :signed false :bit-width {}))", width))};
        auto const scalar{find_test_type(ctx.strings, analyzed.graph, "index").value()};
        EXPECT_EQ(analyzed.graph.bit_width(scalar), width);
    }
}

TEST(Validation, ResolvesLogicalConstructorsWithoutExports) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
      (record inferred (member x i32) (member y bool :default true) (member z i32))
      (record ordered (member x i32) (member y i32) (constructor y x))
      (record all-fields (member x bool :default false) (member y i32) (constructor 'all))
      (record empty (member x bool :default true) (constructor)))")};
    auto const& graph{analyzed.graph};
    auto const parameters = [&](std::string_view name) {
        auto const type{find_test_type(ctx.strings, graph, name).value()};
        std::string result;
        for (auto member : graph.records.constructor_members[type.index()]) {
            result += ctx.strings.view(graph.records.member_name[member]);
        }
        return result;
    };

    EXPECT_EQ(parameters("inferred"), "xz");
    EXPECT_EQ(parameters("ordered"), "yx");
    EXPECT_EQ(parameters("all-fields"), "xy");
    EXPECT_EQ(parameters("empty"), "");
}

TEST(Validation, PropagatesOrdinaryDefaultsAndAcceptsExplicitSentinels) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
      (integer-scalar count :minimum 3 :maximum 10 (code missing :value 0))
      (record outer (member inner inner :default 'default))
      (record inner (member count count :default 'default)
                    (member sentinel count :default 0)
                    (member active bool :default 'default))
      (export-cpp (map count "unsigned") (header "Values.h" outer inner)))")};
    auto const output{render_ok(ctx, analyzed).front().content};
    EXPECT_TRUE(output.contains("count{3}"));
    EXPECT_TRUE(output.contains("sentinel{0}"));
    EXPECT_TRUE(output.contains("active{false}"));
    EXPECT_TRUE(output.contains("inner{}"));

    TestContext invalid;
    auto const result{analyze_source(invalid, R"(
      (record outer (member inner inner :default 'default))
      (record inner (member x bool :default false) (constructor x)))")};
    ASSERT_FALSE(result);
    EXPECT_EQ(invalid.diagnostics.kind(result.error()), DiagnosticKind::UnsupportedTypeDefault);
}

TEST(Validation, ResolvesFloatingDefaultsBeforeExportAtDeclaredPrecision) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
      (record values
        (member small single :default 'default)
        (member wide wide :default 'default)
        (member rounded single :default 0x4000004000000001)
        (member negative wide :default -9223372036854775809)
        (member narrow-zero single :default -0.0)
        (member wide-zero wide :default -0f32))
      (floating-point single :format ieee754-binary32)
      (floating-point wide :format ieee754-binary64))")};
    auto const& records{analyzed.graph.records};
    auto const& values{records.initializer_values};
    auto const& members{records.member_initializer};
    ASSERT_EQ(members.size(), 6u);
    for (auto i : {0u, 2u, 4u}) {
        ASSERT_EQ(members[i].kind, InitializerKind::float32);
        ASSERT_EQ(members[i + 1].kind, InitializerKind::float64);
    }

    EXPECT_EQ(values.float32_values[members[0].index], 0.0f);
    EXPECT_EQ(values.float64_values[members[1].index], 0.0);
    EXPECT_EQ(values.float32_values[members[2].index], 0x1.000002p62f);
    EXPECT_EQ(values.float64_values[members[3].index], -0x1p63);
    EXPECT_TRUE(std::signbit(values.float32_values[members[4].index]));
    EXPECT_TRUE(std::signbit(values.float64_values[members[5].index]));
}

TEST(Validation, RejectsUnsupportedFormatsAndOverflowWithoutExports) {
    TestContext ctx;
    auto const result{analyze_source(ctx, R"(
        (record values (member value single :default -1e39))
        (floating-point single :format ieee754-binary32))")};
    ASSERT_FALSE(result);
    EXPECT_EQ(ctx.diagnostics.kind(result.error()), DiagnosticKind::InitializerExceedsFloatRange);

    TestContext half;
    EXPECT_FALSE(analyze_source(half, "(floating-point half :format ieee754-binary16)"));
}

TEST(Validation, ChecksKnownScalarRepresentationsEvenWithoutMembers) {
    for (
        auto source : {
            R"((integer-scalar index :signed true :minimum 0 :maximum 5 (code missing :value 2147483648))
           (export-cpp (map index "int")))",
            R"((integer-scalar index :bit-width 16) (export-cpp (map index "signed int")))",
            R"((integer-scalar index :bit-width 16) (export-cpp (map index "uint8")))",
            R"((integer-scalar index :bit-width 8) (export-cpp (map index "float")))",
            R"((integer-scalar index :bit-width 1) (export-cpp (map index "bool")))",
            R"((floating-point f :format ieee754-binary32) (export-cpp (map f "int")))",
            R"((floating-point f :format ieee754-binary32) (export-cpp (map f "double")))",
            R"((floating-point f :format ieee754-binary64) (export-cpp (map f "float")))"}) {
        SCOPED_TRACE(source);
        TestContext ctx;
        auto const analyzed{analyze_ok(ctx, source)};
        auto const output{check_export(ctx, analyzed)};
        ASSERT_FALSE(output);
        EXPECT_EQ(ctx.diagnostics.kind(output.error()),
                  DiagnosticKind::ConflictingScalarDescriptionsForCppType);
    }

    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
      (integer-scalar index :bit-width 16)
      (floating-point f :format ieee754-binary32)
      (export-cpp (map index "project::Index") (map f "Scalar")))")};
    EXPECT_TRUE(check_export(ctx, analyzed));
}

TEST(Validation, LowersSignedMinimumAndNormalizesLargerMagnitudesForFloats) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
      (integer-scalar wide :signed true :bit-width 64)
      (record values (member minimum wide :default -9223372036854775808)
                     (member number double :default -9223372036854775809))
      (export-cpp (map wide "std::int64_t") (header "Values.h" values)))")};
    auto const output{render_ok(ctx, analyzed).front().content};
    EXPECT_TRUE(output.contains("(-9223372036854775807"));
    EXPECT_TRUE(output.contains(" - 1)"));
}

TEST(Validation, EnumStringTablesRequireUniqueCodes) {
    TestContext ctx;
    auto render = [&](std::string_view values) {
        auto const source{std::format("(export-cpp (header \"Test.h\" state)) "
                                      "(enum state :helpers (to-string) {})",
                                      values)};
        auto parsed{analyze_source(ctx, source)};
        if (!parsed) {
            return ioj::err<ErrorOr<std::vector<TextArtifact>>>(parsed.error());
        }
        return render_graph(ctx, *parsed);
    };
    EXPECT_TRUE(render("(value first :value -1) (value second :value 2)"));
    EXPECT_TRUE(render("(value first :value 3) (value second :value 7)"));

    auto const failure_result{render("(value first :value 0) (value second :value 0)")};
    ASSERT_FALSE(failure_result);
    auto const message{ctx.diagnostics.message(failure_result.error())};
    EXPECT_NE(message.find("require unique codes"), std::string_view::npos);
    EXPECT_FALSE(render("(value first :value \"external_code\")"));
}

void expect_invalid_schema(std::string_view declaration, DiagnosticKind kind) {
    TestContext ctx;
    auto parsed{analyze_source(ctx, declaration)};
    if (!parsed) {
        EXPECT_EQ(ctx.diagnostics.kind(parsed.error()), kind) << declaration;
        return;
    }
    auto graph{check_export(ctx, *parsed)};
    ASSERT_FALSE(graph) << declaration;
    EXPECT_EQ(ctx.diagnostics.kind(graph.error()), kind) << declaration;
}

TEST(Validation, RejectsInvalidEnumDefinitions) {
    using K = DiagnosticKind;
    expect_invalid_schema("(enum mode)", K::MustHaveValues);
    expect_invalid_schema("(enum mode :signed false (value idle))", K::UnknownProperty);
    expect_invalid_schema(
        "(enum mode (value low :value -1) (value high :value 9223372036854775808))",
        K::EnumDomainOverflow);
    expect_invalid_schema("(enum mode (value value) (value value))", K::ContainsDuplicateName);
    expect_invalid_schema(R"((enum mode (value bad.name)) (export-cpp (header "Mode.h" mode)))",
                          K::InvalidLogicalIdentifier);
}

struct EnumValueCase {
    std::string_view name;
    lispb::SignedMagnitude initializer;
};

struct EnumDomainCase {
    char const* name;
    std::optional<std::uint8_t> bit_width;
    std::vector<EnumValueCase> values;
    std::string_view expected_type;
};

using EnumDomainValidation = testing::TestWithParam<EnumDomainCase>;

TEST_P(EnumDomainValidation, InfersStorageFromCodesAndWidth) {
    auto const& test_case{GetParam()};
    std::string source{"(enum e-mode"};
    if (test_case.bit_width) {
        source += std::format(" :bit-width {}", *test_case.bit_width);
    }
    for (auto const& [name, initializer] : test_case.values) {
        source += std::format(" (value {} :value {})", name, to_string(initializer));
    }
    source += R"() (export-cpp (header "Enums.h" e-mode)))";

    if (test_case.expected_type.empty()) {
        expect_rejected(source);
        return;
    }
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, source))};
    ASSERT_FALSE(files.empty());
    EXPECT_TRUE(files.front().content.contains(
        std::format("using EModeUnderlying = {};", test_case.expected_type)));
}

INSTANTIATE_TEST_SUITE_P(
    Validation,
    EnumDomainValidation,
    testing::Values(
        EnumDomainCase{"InsufficientUnsignedWidth", 2, {{"zero", 0}, {"seven", 7}}, {}},
        EnumDomainCase{"SufficientUnsignedWidth", 3, {{"zero", 0}, {"seven", 7}}, "std::uint8_t"},
        EnumDomainCase{"InsufficientSignedWidth", 3, {{"negative", -1}, {"seven", 7}}, {}},
        EnumDomainCase{"SufficientSignedWidth", 4, {{"negative", -1}, {"seven", 7}}, "std::int8_t"},
        EnumDomainCase{"ByteLimit", std::nullopt, {{"maximum", 255}}, "std::uint8_t"},
        EnumDomainCase{"AboveByteLimit", std::nullopt, {{"maximum", 256}}, "std::uint16_t"},
        EnumDomainCase{
            "SignedByteLimits", std::nullopt, {{"minimum", -128}, {"maximum", 127}}, "std::int8_t"},
        EnumDomainCase{"AboveSignedByteLimit",
                       std::nullopt,
                       {{"minimum", -128}, {"maximum", 128}},
                       "std::int16_t"}),
    [](testing::TestParamInfo<EnumDomainCase> const& info) { return info.param.name; });

TEST(Validation, RejectsInvalidIntegerScalarDomainsAndNamedCodes) {
    using K = DiagnosticKind;
    struct Case {
        std::string_view body;
        K kind;
    };
    for (auto test :
         {Case{":minimum 0 :maximum 7 :bit-width 3 (code invalid :value 8)",
               K::BitWidthIsSmallerThanTheRequiredBits},
          Case{":minimum -1 :maximum 10", K::UnsignedDomainContainsANegativeValue},
          Case{":bit-width 4 (code a :value 0) (code a :value 1)", K::HasDuplicateCode},
          Case{":bit-width 4 (code a :value 0) (code b :value 0)", K::HasDuplicateCodeValue}}) {
        TestContext ctx;
        auto parsed{
            analyze_source(ctx, std::format("(integer-scalar index :signed false {})", test.body))};
        ASSERT_FALSE(parsed) << test.body;
        EXPECT_EQ(ctx.diagnostics.kind(parsed.error()), test.kind) << test.body;
    }
}

TEST(Validation, LogicalScalarNeedsNoCppProjectionOrNamedCodes) {
    TestContext ctx;
    EXPECT_TRUE(check_export(ctx, analyze_ok(ctx, R"(
        (integer-scalar index :bit-width 24)
        (integer-scalar delta :bit-width 16 :signed true)
        (integer-scalar health :bit-width 8 :minimum 0 :maximum 100)
    )")));
}

TEST(Validation, ValidatesEnumModuleConfiguration) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx, R"(
(enum e-mode (value value))
(export-cpp (header "Enums.h" (namespace project e-mode))))")};
    EXPECT_TRUE(lower_graph(ctx, graph));
    expect_invalid_export(R"(
(enum e-mode (value value))
(export-cpp (header "Enums.h" (namespace project:: e-mode))))");
}

TEST(Validation, RejectsInvalidEnumHelpers) {
    using K = DiagnosticKind;
    expect_invalid_schema("(enum mode :helpers (traits traits) (value idle))",
                          K::HasAnInvalidOrDuplicateHelper);
    expect_invalid_schema("(enum mode :helpers (unknown) (value idle))", K::UnknownKeyword);
    for (auto helper : {"to-serialized-string", "try-parse-serialized"}) {
        expect_invalid_schema(std::format("(enum mode :helpers ({}) (value idle))", helper),
                              K::ValueRequiresASerializedName);
    }
}

TEST(Validation, RejectsIncompleteOrAmbiguousSerializedEnumNames) {
    for (auto const value : {"(value other)", "(value other :serialized-name \"idle\")"}) {
        TestContext ctx;
        auto const source{std::format(R"((export-cpp (header "Test.h" mode))
            (enum mode :helpers (try-parse-serialized)
              (value idle :serialized-name "idle") {}))",
                                      value)};
        auto const parsed{analyze_source(ctx, source)};
        EXPECT_FALSE(parsed && render_graph(ctx, *parsed));
    }
}

TEST(Validation, RejectsEnumArrayIndicesWithoutIndexingSupport) {
    for (auto const index : {"i32", "key"}) {
        TestContext ctx;
        auto const source{std::format(R"((export-cpp (header "Test.h" key values))
            (enum key (value idle))
            (enum-array values :index {} :value i32))",
                                      index)};
        expect_rejected(source);
    }
}

TEST(Validation, RejectsInvalidEnumArrayDefinitions) {
    for (auto const values :
         {"(value first :value 0)", "(value first :value 0x0) (value second :value 1)"}) {
        TestContext ctx;
        auto const graph{analyze_ok(ctx,
                                    std::format(R"(
(enum e-mode :enum-array true {})
(export-cpp (header "Enums.h" e-mode)))",
                                                values))};
        EXPECT_TRUE(lower_graph(ctx, graph));
    }

    for (auto const options :
         {":enum-array true (value first :value 0) (value second :value 2)",
          ":enum-array true (value first :value 0) (value second :value 0)",
          ":enum-array true (value first :value 0) (value second :value -1)"}) {
        expect_rejected(
            std::format(R"((enum e-mode {}) (export-cpp (header "Enums.h" e-mode)))", options));
    }
}

TEST(Validation, RejectsImplicitEnumOverflowDuringAnalysis) {
    TestContext ctx;
    auto const graph{analyze_source(
        ctx, "(enum mode (value last :value 18446744073709551615) (value overflow))")};
    ASSERT_FALSE(graph);
    EXPECT_EQ(ctx.diagnostics.kind(graph.error()), DiagnosticKind::ImplicitEnumeratorOverflow);
}

TEST(Validation, RequiresOneExplicitTag) {
    using K = DiagnosticKind;
    expect_invalid_schema("(tagged-union r (case a))", K::ExpectedForm);
    expect_invalid_schema("(tagged-union r (tag kind) (tag other) (case a))",
                          K::TaggedUnionHasMoreThanOneTag);
    expect_invalid_schema("(tagged-union r (tag kind :signed true) (case a))", K::UnknownProperty);
}

TEST(Validation, RejectsEmptyNamespace) {
    expect_rejected(
        R"((table f-data (column values i32)) (export-cpp (header "Soa.h" (namespace "" f-data))))");
}

TEST(Validation, RejectsInvalidExports) {
    for (auto source :
         {R"((record value (member x i32)) (export-cpp (map value "FValue" :header "")))",
          R"((record value) (export-cpp (header "" value)))",
          R"((export-cpp (header "A.h" missing)))",
          R"((record value) (export-cpp (header "A.h" value) (header "B.h" value)))",
          R"((integer-scalar value :bit-width 16) (export-cpp (map value "std::uint8_t")))"}) {
        TestContext ctx;
        auto parsed{analyze_source(ctx, source)};
        EXPECT_FALSE(parsed && lower_graph(ctx, *parsed)) << source;
    }
}

TEST(Validation, RejectsDuplicateSoaMembers) {
    TestContext ctx;
    auto const graph{analyze_source(ctx, R"((table f-data (column values i32) (column values real))
(export-cpp (header "Soa.h" f-data)))")};
    ASSERT_FALSE(graph);
    EXPECT_EQ(ctx.diagnostics.kind(graph.error()), DiagnosticKind::ContainsDuplicateName);
}

struct InvalidSchemaTextCase {
    char const* name;
    std::string_view value;
};

using InvalidSoaMemberName = testing::TestWithParam<InvalidSchemaTextCase>;

TEST_P(InvalidSoaMemberName, RejectsReservedNamesAndGeneratedApiCollisions) {
    TestContext ctx;
    auto const graph{analyze_source(
        ctx,
        std::format(R"((export-cpp (header "Soa.h" f-data)) (table f-data (column {} i32)))",
                    GetParam().value))};
    EXPECT_FALSE(graph && lower_graph(ctx, *graph));
}

INSTANTIATE_TEST_SUITE_P(Validation,
                         InvalidSoaMemberName,
                         testing::Values(InvalidSchemaTextCase{"Keyword", "class"},
                                         InvalidSchemaTextCase{"DoubleUnderscore", "__generated"},
                                         InvalidSchemaTextCase{"ReservedPrefix", "_Reserved"},
                                         InvalidSchemaTextCase{"Num", "num"},
                                         InvalidSchemaTextCase{"Reset", "reset"},
                                         InvalidSchemaTextCase{"CopyElement", "copy-element"}),
                         [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) {
                             return info.param.name;
                         });

TEST(Validation, ResolvesExactHyphenatedMemberType) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
      (integer-scalar max-speed :bit-width 32)
      (record limits (member speed max-speed)))")};
    auto const& graph{analyzed.graph};
    auto const limits{find_test_type(ctx.strings, graph, "limits").value()};
    auto const speed{find_test_type(ctx.strings, graph, "max-speed").value()};

    auto const range{graph.records.member_ranges[limits.index()]};
    ASSERT_EQ(range.count, 1U);
    EXPECT_EQ(graph.records.member_type.type(range.offset), speed);
}

TEST(Validation, RejectsUnknownSoaTypeReferences) {
    TestContext ctx;
    EXPECT_FALSE(analyze_source(ctx, "(table data (column items missing))"));
}

TEST(Validation, RejectsCollidingGeneratedSoaTypeNames) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx, R"(
      (export-cpp (header "Soa.h" item2 item-2))
        (table item2 (column values i32))
        (table item-2 (column values i32)))")};
    EXPECT_FALSE(lower_graph(ctx, graph));
}

TEST(Validation, RejectsReservedSoaNamespaceNames) {
    expect_invalid_export(
        R"((table class (column values i32)) (export-cpp (header "Soa.h" class)))");
}

TEST(Validation, NormalModuleReservesGeneratedNamesAcrossDeclarationKinds) {
    for (auto schema : {R"((table item2 (column values i32)) (enum item-2 (value one))
                           (export-cpp (header "Mixed.h" item2 item-2)))",
                        R"((table item2 (column values i32)) (record item-2 (member value i32))
                           (export-cpp (header "Mixed.h" item2 item-2)))"}) {
        TestContext ctx;
        auto const graph{analyze_ok(ctx, schema)};
        EXPECT_FALSE(lower_graph(ctx, graph));
    }

    TestContext ctx;
    EXPECT_TRUE(lower_graph(ctx, analyze_ok(ctx, R"(
        (enum state (value one)) (record snapshot (member value i32))
        (export-cpp (header "Mixed.h" state snapshot))
    )")));
}

using IncompleteEquivalentType = testing::TestWithParam<InvalidSchemaTextCase>;

TEST_P(IncompleteEquivalentType, RejectsIncompleteMappings) {
    TestContext ctx;
    auto graph{
        analyze_ok(ctx, std::format("(export-cpp (header \"Test.h\" rows)) {}", GetParam().value))};
    EXPECT_FALSE(lower_graph(ctx, graph));
}

INSTANTIATE_TEST_SUITE_P(
    Validation,
    IncompleteEquivalentType,
    testing::Values(
        InvalidSchemaTextCase{"MissingType", "(table rows (column xs real :equivalent-member x))"},
        InvalidSchemaTextCase{"MissingMember",
                              "(record pair (member x real) (member y real)) (export-cpp (map pair "
                              "\"Pair\")) (table rows :equivalent-type pair (column xs real "
                              ":equivalent-accessor true))"},
        InvalidSchemaTextCase{"UnmappedMember",
                              "(record pair (member x real) (member y real)) (export-cpp (map pair "
                              "\"Pair\")) (table rows :equivalent-type pair (column xs real "
                              ":equivalent-member x) (column ys real))"}),
    [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) { return info.param.name; });

} // namespace
} // namespace lispb::cpp

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
