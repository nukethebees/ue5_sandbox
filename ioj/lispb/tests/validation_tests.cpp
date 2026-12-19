#include "test_context.h"
#include "test_utilities.h"
#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/generated_file.h>
#include <lispb/semantic_model.h>
#include <lispb/signed_magnitude.h>
#include <lispb/type_graph.h>

#include <gtest/gtest.h>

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
    EXPECT_NE(ctx.diagnostics.kind(result.error()), DiagnosticKind::success);
}

TEST(Validation, RejectsInvalidWidthsBeforeNarrowing) {
    for (auto width : {0, 65, 257}) {
        TestContext ctx;
        auto const parsed{analyze_source(
            ctx,
            std::format(
                R"((enum Choice :bit-width {} (value First)) (export-cpp (header "Widths.h" Choice)))",
                width))};
        ASSERT_FALSE(parsed);
        EXPECT_EQ(ctx.diagnostics.kind(parsed.error()), DiagnosticKind::must_be_in_the_range_got);
    }
    for (auto width : {1, 64}) {
        TestContext ctx;
        auto const analyzed{analyze_ok(
            ctx, std::format(R"((integer-scalar Index :signed false :bit-width {}))", width))};
        auto const scalar{find_test_type(ctx.strings, analyzed.graph, "Index").value()};
        EXPECT_EQ(analyzed.graph.integer_scalars.bit_width[scalar].get(), width);
    }
}

TEST(Validation, RejectsOutOfRangeCppLiteralsBeforeLowering) {
    auto const member{"(member number Double :default -9223372036854775809)"};
    TestContext ctx;
    auto const graph{analyze_ok(
        ctx, std::format(R"((record Sample {}) (export-cpp (header "Values.h" Sample)))", member))};
    auto const output{check_export(ctx, graph)};
    ASSERT_FALSE(output);
    EXPECT_EQ(ctx.diagnostics.kind(output.error()),
              DiagnosticKind::cpp_initializer_is_below_int64_min);
}

TEST(Validation, EnumStringTablesRequireUniqueCodes) {
    TestContext ctx;
    auto render = [&](std::string_view values) {
        auto const source{std::format("(export-cpp (header \"Test.h\" State)) "
                                      "(enum State :helpers (to-string) {})",
                                      values)};
        auto parsed{analyze_source(ctx, source)};
        if (!parsed) {
            return ioj::err<ErrorOr<std::vector<GeneratedFile>>>(parsed.error());
        }
        return render_graph(ctx, *parsed);
    };
    EXPECT_TRUE(render("(value First :value -1) (value Second :value 2)"));
    EXPECT_TRUE(render("(value First :value 3) (value Second :value 7)"));

    auto const failure_result{render("(value First :value 0) (value Second :value 0)")};
    ASSERT_FALSE(failure_result);
    auto const message{ctx.diagnostics.message(failure_result.error())};
    EXPECT_NE(message.find("require unique codes"), std::string_view::npos);
    EXPECT_FALSE(render("(value First :value \"external_code\")"));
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
    expect_invalid_schema("(enum Mode)", K::must_have_values);
    expect_invalid_schema("(enum Mode :signed false (value Idle))", K::unknown_property);
    expect_invalid_schema("(enum Mode :count Count (value Count))",
                          K::count_must_follow_at_least_one_value);
    expect_invalid_schema(
        "(enum Mode (value Low :value -1) (value High :value 9223372036854775808))",
        K::enum_domain_overflow);
    expect_invalid_schema("(enum Mode (value Value) (value Value))", K::contains_duplicate_name);
    expect_invalid_schema(R"((enum Mode (value bad.name)) (export-cpp (header "Mode.h" Mode)))",
                          K::must_be_a_cpp_identifier);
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
    std::string source{"(enum EMode"};
    if (test_case.bit_width) {
        source += std::format(" :bit-width {}", *test_case.bit_width);
    }
    for (auto const& [name, initializer] : test_case.values) {
        source += std::format(" (value {} :value {})", name, to_string(initializer));
    }
    source += R"() (export-cpp (header "Enums.h" EMode)))";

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
        EnumDomainCase{"InsufficientUnsignedWidth", 2, {{"Zero", 0}, {"Seven", 7}}, {}},
        EnumDomainCase{"SufficientUnsignedWidth", 3, {{"Zero", 0}, {"Seven", 7}}, "std::uint8_t"},
        EnumDomainCase{"InsufficientSignedWidth", 3, {{"Negative", -1}, {"Seven", 7}}, {}},
        EnumDomainCase{"SufficientSignedWidth", 4, {{"Negative", -1}, {"Seven", 7}}, "std::int8_t"},
        EnumDomainCase{"ByteLimit", std::nullopt, {{"Maximum", 255}}, "std::uint8_t"},
        EnumDomainCase{"AboveByteLimit", std::nullopt, {{"Maximum", 256}}, "std::uint16_t"},
        EnumDomainCase{
            "SignedByteLimits", std::nullopt, {{"Minimum", -128}, {"Maximum", 127}}, "std::int8_t"},
        EnumDomainCase{"AboveSignedByteLimit",
                       std::nullopt,
                       {{"Minimum", -128}, {"Maximum", 128}},
                       "std::int16_t"}),
    [](testing::TestParamInfo<EnumDomainCase> const& info) { return info.param.name; });

TEST(Validation, RejectsInvalidIntegerScalarDomainsAndNamedCodes) {
    using K = DiagnosticKind;
    struct Case {
        std::string_view body;
        K kind;
    };
    for (auto test :
         {Case{":minimum 0 :maximum 7 :bit-width 3 (code Invalid :value 8)",
               K::bit_width_is_smaller_than_the_required_bits},
          Case{":minimum -1 :maximum 10", K::unsigned_domain_contains_a_negative_value},
          Case{":bit-width 4 (code Invalid :value 10 :sentinel true)", K::unknown_property},
          Case{":bit-width 4 (code A :value 0) (code A :value 1)", K::has_duplicate_code},
          Case{":bit-width 4 (code A :value 0) (code B :value 0)", K::has_duplicate_code_value}}) {
        TestContext ctx;
        auto parsed{
            analyze_source(ctx, std::format("(integer-scalar Index :signed false {})", test.body))};
        ASSERT_FALSE(parsed) << test.body;
        EXPECT_EQ(ctx.diagnostics.kind(parsed.error()), test.kind) << test.body;
    }
}

TEST(Validation, LogicalScalarNeedsNoCppProjectionOrNamedCodes) {
    TestContext ctx;
    EXPECT_TRUE(check_export(ctx, analyze_ok(ctx, R"(
        (integer-scalar Index :bit-width 24)
        (integer-scalar Delta :bit-width 16 :signed true)
        (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100)
    )")));
}

TEST(Validation, ValidatesEnumModuleConfiguration) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx, R"(
(enum EMode (value Value))
(export-cpp (header "Enums.h" (namespace project EMode))))")};
    EXPECT_TRUE(lower_graph(ctx, graph));
    expect_invalid_export(R"(
(enum EMode (value Value))
(export-cpp (header "Enums.h" (namespace project:: EMode))))");
}

TEST(Validation, RejectsInvalidEnumHelpers) {
    using K = DiagnosticKind;
    expect_invalid_schema("(enum Mode :helpers (traits traits) (value Idle))",
                          K::has_an_invalid_or_duplicate_helper);
    expect_invalid_schema("(enum Mode :helpers (unknown) (value Idle))", K::unknown_keyword);
    for (auto helper : {"to-serialized-string", "try-parse-serialized"}) {
        expect_invalid_schema(std::format("(enum Mode :helpers ({}) (value Idle))", helper),
                              K::value_requires_a_serialized_name);
    }
}

TEST(Validation, RejectsIncompleteOrAmbiguousSerializedEnumNames) {
    for (auto const value : {"(value Other)", "(value Other :serialized-name \"idle\")"}) {
        TestContext ctx;
        auto const source{std::format(R"((export-cpp (header "Test.h" Mode))
            (enum Mode :helpers (try-parse-serialized)
              (value Idle :serialized-name "idle") {}))",
                                      value)};
        auto const parsed{analyze_source(ctx, source)};
        EXPECT_FALSE(parsed && render_graph(ctx, *parsed));
    }
}

TEST(Validation, RejectsEnumArrayIndicesWithoutIndexingSupport) {
    for (auto const index : {"NativeInt", "Key"}) {
        TestContext ctx;
        auto const source{std::format(R"((export-cpp (header "Test.h" Key Values))
            (enum Key (value Idle))
            (enum-array Values :index {} :value NativeInt))",
                                      index)};
        expect_rejected(source);
    }
}

TEST(Validation, RejectsInvalidEnumArrayDefinitions) {
    for (auto const values :
         {"(value First :value 0)", "(value First :value 0x0) (value Second :value 1)"}) {
        TestContext ctx;
        auto const graph{analyze_ok(ctx,
                                    std::format(R"(
(enum EMode :enum-array true {})
(export-cpp (header "Enums.h" EMode)))",
                                                values))};
        EXPECT_TRUE(lower_graph(ctx, graph));
    }

    for (auto const options :
         {":enum-array true (value First :value 0) (value Second :value 2)",
          ":enum-array true (value First :value 0) (value Second :value 0)",
          ":enum-array true (value First :value 0) (value Second :value -1)",
          ":count Value (value Value)",
          ":enum-array true :count Missing (value Value)",
          ":enum-array true :count COUNT (value Value) (value COUNT) (value After)",
          ":enum-array true :count COUNT (value Value) (value COUNT)",
          ":enum-array true :count COUNT (value COUNT)"}) {
        expect_rejected(
            std::format(R"((enum EMode {}) (export-cpp (header "Enums.h" EMode)))", options));
    }
}

TEST(Validation, RejectsImplicitEnumOverflowDuringAnalysis) {
    TestContext ctx;
    auto const graph{analyze_source(
        ctx, "(enum Mode (value Last :value 18446744073709551615) (value Overflow))")};
    ASSERT_FALSE(graph);
    EXPECT_EQ(ctx.diagnostics.kind(graph.error()), DiagnosticKind::implicit_enumerator_overflow);
}

TEST(Validation, RequiresOneExplicitTag) {
    using K = DiagnosticKind;
    expect_invalid_schema("(tagged-union R (case A))", K::expected_form);
    expect_invalid_schema("(tagged-union R (tag Kind) (tag Other) (case A))",
                          K::tagged_union_has_more_than_one_tag);
    expect_invalid_schema("(tagged-union R (tag Kind :signed true) (case A))", K::unknown_property);
}

TEST(Validation, RejectsEmptyNamespace) {
    expect_rejected(
        R"((table FData (column values I32)) (export-cpp (header "Soa.h" (namespace "" FData))))");
}

TEST(Validation, RejectsInvalidExports) {
    for (auto source :
         {R"((external-type Value) (export-cpp (map Value "FValue" :header "")))",
          R"((record Value) (export-cpp (header "" Value)))",
          R"((export-cpp (header "A.h" Missing)))",
          R"((record Value) (export-cpp (header "A.h" Value) (header "B.h" Value)))",
          R"((integer-scalar Value :bit-width 16) (export-cpp (map Value "std::uint8_t")))"}) {
        TestContext ctx;
        auto parsed{analyze_source(ctx, source)};
        EXPECT_FALSE(parsed && lower_graph(ctx, *parsed)) << source;
    }
}

TEST(Validation, RejectsDuplicateSoaMembers) {
    TestContext ctx;
    auto const graph{analyze_source(ctx, R"((table FData (column values I32) (column values Real))
(export-cpp (header "Soa.h" FData)))")};
    ASSERT_FALSE(graph);
    EXPECT_EQ(ctx.diagnostics.kind(graph.error()), DiagnosticKind::contains_duplicate_name);
}

TEST(Validation, RejectsIncompleteSoaFieldMaskDeclarations) {
    for (auto const option : {":field-mask-name FFieldMask", ":field-enum-name EField"}) {
        expect_invalid_export(std::format(R"((table FData {}
    (column masks FFieldMask) (column values I32 :mask-field true))
(export-cpp (header "Soa.h" FData)))",
                                          option));
    }
}

TEST(Validation, RejectsInvalidSoaFieldMaskMembers) {
    for (auto const members : {"(column masks U8) (column values I32 :mask-field true)",
                               "(column masks FFieldMask) (column values I32)"}) {
        expect_invalid_export(
            std::format(R"((table FData :field-mask-name FFieldMask :field-enum-name EField {})
(export-cpp (header "Soa.h" FData)))",
                        members));
    }
    expect_invalid_export(R"((table FData (column values I32 :mask-field true))
(export-cpp (header "Soa.h" FData)))");
}

TEST(Validation, RejectsInvalidSoaMaskDimensions) {
    auto check = [](std::string_view dimensions, DiagnosticKind kind) {
        expect_invalid_schema(
            std::format(R"((table FData :field-mask-name FFieldMask :field-enum-name EField
(column masks FFieldMask) (column values I32 :mask-field true :mask-dimensions {})) (export-cpp (header "Mask.h" FData)))",
                        dimensions),
            kind);
    };
    check(R"(((field-index "4") (field_index "2")))",
          DiagnosticKind::soa_mask_field_has_duplicate_dimension_names);
    check(R"(((field.index "4")))", DiagnosticKind::must_be_a_cpp_identifier);
}
struct InvalidSchemaTextCase {
    char const* name;
    std::string_view value;
};

using InvalidSoaMemberName = testing::TestWithParam<InvalidSchemaTextCase>;

TEST_P(InvalidSoaMemberName, RejectsReservedNamesAndGeneratedApiCollisions) {
    TestContext ctx;
    auto const graph{analyze_ok(
        ctx,
        std::format(R"((export-cpp (header "Soa.h" FData)) (table FData (column {} I32)))",
                    GetParam().value))};
    EXPECT_FALSE(lower_graph(ctx, graph));
}

INSTANTIATE_TEST_SUITE_P(Validation,
                         InvalidSoaMemberName,
                         testing::Values(InvalidSchemaTextCase{"Keyword", "class"},
                                         InvalidSchemaTextCase{"DoubleUnderscore", "__generated"},
                                         InvalidSchemaTextCase{"ReservedPrefix", "_Reserved"},
                                         InvalidSchemaTextCase{"Num", "num"},
                                         InvalidSchemaTextCase{"Reset", "reset"},
                                         InvalidSchemaTextCase{"CopyElement", "copy_element"}),
                         [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) {
                             return info.param.name;
                         });

TEST(Validation, ResolvesHyphenatedMemberTypeToCanonicalName) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
      (integer-scalar Max_Speed :bit-width 32)
      (record Limits (member speed Max-Speed)))")};
    auto const& graph{analyzed.graph};
    auto const limits{find_test_type(ctx.strings, graph, "Limits").value()};
    auto const speed{find_test_type(ctx.strings, graph, "Max_Speed").value()};

    auto const& members{graph.records.members[limits]};
    ASSERT_EQ(members.size(), 1U);
    EXPECT_EQ(analyzed.semantic.children.type.type(members.front()), speed);
}

TEST(Validation, RejectsUnknownSoaTypeReferences) {
    TestContext ctx;
    EXPECT_FALSE(analyze_source(ctx, "(table Data (column items missing))"));
}

TEST(Validation, RejectsCollidingGeneratedSoaTypeNames) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx, R"(
      (export-cpp (header "Soa.h" FData F_Data))
        (table FData (column values I32))
        (table F_Data (column values I32)))")};
    EXPECT_FALSE(lower_graph(ctx, graph));
}

TEST(Validation, RejectsReservedSoaNamespaceNames) {
    expect_invalid_export(
        R"((table Class (column values I32)) (export-cpp (header "Soa.h" Class)))");
}

TEST(Validation, NormalModuleReservesGeneratedNamesAcrossDeclarationKinds) {
    for (auto schema : {R"((table Foo (column values I32)) (enum foo (value One))
                           (export-cpp (header "Mixed.h" Foo foo)))",
                        R"((table Foo (column values I32)) (record foo (member value I32))
                           (export-cpp (header "Mixed.h" Foo foo)))"}) {
        TestContext ctx;
        auto const graph{analyze_ok(ctx, schema)};
        EXPECT_FALSE(lower_graph(ctx, graph));
    }

    TestContext ctx;
    EXPECT_TRUE(lower_graph(ctx, analyze_ok(ctx, R"(
        (enum State (value One)) (record Snapshot (member value I32))
        (export-cpp (header "Mixed.h" State Snapshot))
    )")));
}

using IncompleteEquivalentType = testing::TestWithParam<InvalidSchemaTextCase>;

TEST_P(IncompleteEquivalentType, RejectsIncompleteMappings) {
    TestContext ctx;
    auto graph{
        analyze_ok(ctx, std::format("(export-cpp (header \"Test.h\" Rows)) {}", GetParam().value))};
    EXPECT_FALSE(lower_graph(ctx, graph));
}

INSTANTIATE_TEST_SUITE_P(
    Validation,
    IncompleteEquivalentType,
    testing::Values(
        InvalidSchemaTextCase{"MissingType", "(table Rows (column xs Real :equivalent-member x))"},
        InvalidSchemaTextCase{
            "MissingMember",
            "(external-type Pair) (table Rows :equivalent-type Pair (column xs Real "
            ":equivalent-accessor true))"},
        InvalidSchemaTextCase{
            "UnmappedMember",
            "(external-type Pair) (table Rows :equivalent-type Pair (column xs Real "
            ":equivalent-member x) (column ys Real))"},
        InvalidSchemaTextCase{"ConstructorWithoutType",
                              "(table Rows :equivalent-constructor make_pair (column xs Real))"}),
    [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) { return info.param.name; });

} // namespace
} // namespace lispb::cpp

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
