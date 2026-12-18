#include "test_context.h"
#include "test_utilities.h"
#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/enum_signedness.h>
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
#include <utility>
#include <vector>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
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
    for (auto member :
         {"(member number @Double :default -9223372036854775809)",
          "(function run @Void (parameter number @Double :default -9223372036854775809))"}) {
        TestContext ctx;
        auto const graph{analyze_ok(
            ctx,
            std::format(R"((record Sample {}) (export-cpp (header "Values.h" Sample)))", member))};
        auto const output{check_export(ctx, graph)};
        ASSERT_FALSE(output);
        EXPECT_EQ(ctx.diagnostics.kind(output.error()),
                  DiagnosticKind::cpp_initializer_is_below_int64_min);
    }
}

TEST(Validation, EnumStringTablesRequireKnownUniqueCodes) {
    TestContext ctx;
    auto render = [&](std::string_view values) {
        auto const source{std::format("(export-cpp (header \"Test.h\" :source \"Test.cpp\" State)) "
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
    EXPECT_NE(message.find("known, unique codes"), std::string_view::npos);
    EXPECT_FALSE(render("(value First :value \"external_code\")"));
}

TEST(Validation, FunctionQualifiersAreSharedByRecordsAndAllSoaReceivers) {
    auto const check = [](std::string_view result,
                          std::string_view options,
                          std::string_view error = {},
                          std::string_view receiver = "record") {
        auto const record{receiver == "record"};
        auto const source{std::format(R"(
({} Owner {} ({} read {} :const true :nodiscard true {}))
(export-cpp (header "Test.h" :source "Test.cpp" Owner)))",
                                      record ? "record" : "table",
                                      record ? "" : "(column values @I32)",
                                      record ? "function" : receiver,
                                      result,
                                      options)};
        SCOPED_TRACE(source);
        TestContext ctx;
        auto const graph{analyze_ok(ctx, source)};
        auto const output{check_export(ctx, graph)};
        if (error.empty()) {
            EXPECT_TRUE(output);
        } else {
            ASSERT_FALSE(output);
            auto const message{ctx.diagnostics.message(output.error())};
            EXPECT_TRUE(message.contains(error)) << message;
        }
    };

    check("@NativeInt", R"(:constexpr true :body ("return 7;"))");
    check("@NativeInt", ":constexpr true", "constexpr function requires a generated header body");
    check("@NativeInt",
          R"(:constexpr true :definition-in-source true :body ("return 7;"))",
          "constexpr function requires a generated header body");
    check(
        "@Void", R"(:constexpr true :body ("return;"))", "nodiscard function must not return void");
    check("@Auto",
          R"(:trailing-return-type @Void :constexpr true :body ("return;"))",
          "nodiscard function must not return void");
    check("@NativeInt",
          R"(:inline true :definition-in-source true :body ("return 7;"))",
          "must not be both inline and defined in the source");
    check("@NativeInt",
          R"(:template-parameters "typename T" :definition-in-source true :body ("return 7;"))",
          "function templates must be defined in the header");
    check("(type-ref @Void :form pointer)", R"(:constexpr true :body ("return nullptr;"))");
    check(
        "@Auto",
        R"(:trailing-return-type (type-ref @Void :form pointer) :constexpr true :body ("return nullptr;"))");
    check("@Auto", ":trailing-return-type (type-ref @Void :form pointer)");

    for (auto const receiver : {"record", "function", "view-function", "mutable-view-function"}) {
        check("@NativeInt", ":static true", "must not be both static and const", receiver);
    }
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
    EnumSignedness signedness;
    std::vector<EnumValueCase> values;
    std::string_view expected_type;
};

using EnumDomainValidation = testing::TestWithParam<EnumDomainCase>;

TEST_P(EnumDomainValidation, AppliesWidthAndSignednessToKnownValues) {
    auto const& test_case{GetParam()};
    std::string source{"(enum EMode"};
    if (test_case.bit_width) {
        source += std::format(" :bit-width {}", *test_case.bit_width);
    }
    if (test_case.signedness != EnumSignedness::unspecified) {
        source += std::format(" :signed {}", test_case.signedness == EnumSignedness::signed_);
    }
    for (auto const& [name, initializer] : test_case.values) {
        source += std::format(" (value {} :value {})", name, to_string(initializer));
    }
    source += R"() (export-cpp (header "Enums.h" :source "Enums.cpp" EMode)))";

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

INSTANTIATE_TEST_SUITE_P(Validation,
                         EnumDomainValidation,
                         testing::Values(EnumDomainCase{"InsufficientUnsignedWidth",
                                                        2,
                                                        EnumSignedness::unspecified,
                                                        {{"Zero", 0}, {"Seven", 7}},
                                                        {}},
                                         EnumDomainCase{"SufficientUnsignedWidth",
                                                        3,
                                                        EnumSignedness::unspecified,
                                                        {{"Zero", 0}, {"Seven", 7}},
                                                        "std::uint8_t"},
                                         EnumDomainCase{"NegativeUnsignedValue",
                                                        std::nullopt,
                                                        EnumSignedness::unsigned_,
                                                        {{"Negative", -1}, {"Positive", 1}},
                                                        {}},
                                         EnumDomainCase{"InsufficientSignedWidth",
                                                        3,
                                                        EnumSignedness::signed_,
                                                        {{"Zero", 0}, {"Seven", 7}},
                                                        {}},
                                         EnumDomainCase{"SufficientSignedWidth",
                                                        4,
                                                        EnumSignedness::signed_,
                                                        {{"Zero", 0}, {"Seven", 7}},
                                                        "std::int8_t"},
                                         EnumDomainCase{"ByteLimit",
                                                        std::nullopt,
                                                        EnumSignedness::unspecified,
                                                        {{"Maximum", 255}},
                                                        "std::uint8_t"},
                                         EnumDomainCase{"AboveByteLimit",
                                                        std::nullopt,
                                                        EnumSignedness::unspecified,
                                                        {{"Maximum", 256}},
                                                        "std::uint16_t"},
                                         EnumDomainCase{"SignedByteLimits",
                                                        std::nullopt,
                                                        EnumSignedness::unspecified,
                                                        {{"Minimum", -128}, {"Maximum", 127}},
                                                        "std::int8_t"},
                                         EnumDomainCase{"AboveSignedByteLimit",
                                                        std::nullopt,
                                                        EnumSignedness::unspecified,
                                                        {{"Minimum", -128}, {"Maximum", 128}},
                                                        "std::int16_t"}),
                         [](testing::TestParamInfo<EnumDomainCase> const& info) {
                             return info.param.name;
                         });

TEST(Validation, RejectsInvalidIntegerScalarDomainsAndNamedCodes) {
    using K = DiagnosticKind;
    struct Case {
        std::string_view body;
        K kind;
    };
    for (auto test :
         {Case{":minimum 0 :maximum 7 :bit-width 3 (code Invalid :value 8 :sentinel true)",
               K::bit_width_is_smaller_than_the_required_bits},
          Case{":minimum -1 :maximum 10", K::unsigned_domain_contains_a_negative_value},
          Case{":bit-width 4 (code Invalid :value 10 :sentinel true)",
               K::sentinel_must_be_outside_the_live_range},
          Case{":minimum 0 :maximum 10 (code Unknown :value 11)",
               K::non_sentinel_must_be_inside_the_live_range},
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

TEST(Validation, ValidatesRelationshipUnitsAndSignedness) {
    using K = DiagnosticKind;
    struct Case {
        std::string_view relation;
        K expected;
    };
    for (auto test :
         {Case{"references @Target", K::success},
          Case{"offset_into @Target", K::offset_into_requires_an_explicit_unit},
          Case{"references @Target :unit elements", K::unit_is_only_valid_for_offset_into},
          Case{"offset_into @Target :unit bytes", K::success}}) {
        for (auto owner : {"(table User (column value @U32 {}))",
                           "(record User (member value @U32 {}))",
                           "(integer-scalar User :signed false :bit-width 8 {})"}) {
            TestContext ctx;
            auto relation{std::format("(relation {})", test.relation)};
            auto const source{std::format(
                R"((record Target (member value @U32)) {} (export-cpp (header "Values.h" Target User)))",
                std::vformat(owner, std::make_format_args(relation)))};
            SCOPED_TRACE(source);
            auto graph{analyze_source(ctx, source)};
            if (test.expected == K::success) {
                ASSERT_TRUE(graph);
                EXPECT_TRUE(lower_graph(ctx, *graph));
            } else {
                ASSERT_FALSE(graph);
                EXPECT_EQ(ctx.diagnostics.kind(graph.error()), test.expected);
            }
        }
    }
    for (auto relation :
         {"index_into @Target", "count_of @Target", "offset_into @Target :unit bytes"}) {
        TestContext ctx;
        auto graph{analyze_source(
            ctx,
            std::format("(integer-scalar Target :bit-width 8) "
                        "(integer-scalar User :signed true :bit-width 8 (relation {}))",
                        relation))};
        ASSERT_FALSE(graph);
        EXPECT_EQ(ctx.diagnostics.kind(graph.error()),
                  K::relationship_s_requires_an_unsigned_integer_scalar);
    }
}

TEST(Validation, ValidatesEnumModuleConfiguration) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx, R"(
(enum EMode (value Value))
(export-cpp (header "Enums.h" :source "Enums.cpp" (namespace project EMode))))")};
    EXPECT_TRUE(lower_graph(ctx, graph));
    expect_invalid_export(R"(
(enum EMode (value Value))
(export-cpp (header "Enums.h" :source "Enums.cpp" (namespace project:: EMode))))");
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
    for (auto const index : {"@NativeInt", "@Key"}) {
        TestContext ctx;
        auto const source{std::format(R"((export-cpp (header "Test.h" Key Values))
            (enum Key (value Idle))
            (enum-array Values :index {} :value @NativeInt))",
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

TEST(Validation, RequiresKnownSemanticFactsWhenEnumBackingIsDerived) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx, R"(
(enum NativeMode :bit-width 12 :signed false (value Idle :value 0) (value Active))
(export-cpp (header "NativeEnums.h" (namespace project NativeMode))))")};
    EXPECT_TRUE(lower_graph(ctx, graph));
    expect_rejected(R"(
(enum NativeMode (value Idle :value 18446744073709551615) (value Active))
(export-cpp (header "NativeEnums.h" (namespace project NativeMode))))");
}

TEST(Validation, RejectsEmptyNamespace) {
    expect_rejected(
        R"((table FData (column values @I32)) (export-cpp (header "Soa.h" (namespace "" FData))))");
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
    auto const graph{analyze_source(ctx, R"((table FData (column values @I32) (column values @Real))
(export-cpp (header "Soa.h" FData)))")};
    ASSERT_FALSE(graph);
    EXPECT_EQ(ctx.diagnostics.kind(graph.error()), DiagnosticKind::contains_duplicate_name);
}

TEST(Validation, RejectsIncompleteSoaFieldMaskDeclarations) {
    for (auto const option : {":field-mask-name FFieldMask", ":field-enum-name EField"}) {
        expect_invalid_export(std::format(R"((table FData {}
    (column masks @FFieldMask) (column values @I32 :mask-field true))
(export-cpp (header "Soa.h" FData)))",
                                          option));
    }
}

TEST(Validation, RejectsInvalidSoaFieldMaskMembers) {
    for (auto const members : {"(column masks @U8) (column values @I32 :mask-field true)",
                               "(column masks @FFieldMask) (column values @I32)"}) {
        expect_invalid_export(
            std::format(R"((table FData :field-mask-name FFieldMask :field-enum-name EField {})
(export-cpp (header "Soa.h" FData)))",
                        members));
    }
    expect_invalid_export(R"((table FData (column values @I32 :mask-field true))
(export-cpp (header "Soa.h" FData)))");
}

TEST(Validation, RejectsInvalidSoaMaskDimensions) {
    auto check = [](std::string_view dimensions, DiagnosticKind kind) {
        expect_invalid_schema(
            std::format(R"((table FData :field-mask-name FFieldMask :field-enum-name EField
(column masks @FFieldMask) (column values @I32 :mask-field true :mask-dimensions {})) (export-cpp (header "Mask.h" FData)))",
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
        std::format(R"((export-cpp (header "Soa.h" FData)) (table FData (column {} @I32)))",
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
      (record Limits (member speed @Max-Speed)))")};
    auto const& graph{analyzed.graph};
    auto const limits{find_test_type(ctx.strings, graph, "Limits").value()};
    auto const speed{find_test_type(ctx.strings, graph, "Max_Speed").value()};

    auto const& members{graph.records.members[limits]};
    ASSERT_EQ(members.size(), 1U);
    EXPECT_EQ(analyzed.semantic.children.type.type(members.front()), speed);
}

TEST(Validation, RejectsUnknownSoaTypeReferences) {
    TestContext ctx;
    EXPECT_FALSE(analyze_source(ctx, "(table Data (column items @missing))"));
}

TEST(Validation, RejectsCollidingGeneratedSoaTypeNames) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx, R"(
      (export-cpp (header "Soa.h" :source "Soa.cpp" FData F_Data))
        (table FData (column values @I32))
        (table F_Data (column values @I32)))")};
    EXPECT_FALSE(lower_graph(ctx, graph));
}

TEST(Validation, RejectsReservedSoaNamespaceNames) {
    expect_invalid_export(
        R"((table Class (column values @I32)) (export-cpp (header "Soa.h" Class)))");
}

using BlankSoaUsingDeclaration = testing::TestWithParam<InvalidSchemaTextCase>;

TEST_P(BlankSoaUsingDeclaration, RejectsBlankDeclarations) {
    expect_invalid_export(
        std::format(R"((table FData :using-declarations ("{}") (column values @I32))
(export-cpp (header "Soa.h" FData)))",
                    GetParam().value));
}

INSTANTIATE_TEST_SUITE_P(Validation,
                         BlankSoaUsingDeclaration,
                         testing::Values(InvalidSchemaTextCase{"Empty", ""},
                                         InvalidSchemaTextCase{"Whitespace", R"( \t\r\n)"}),
                         [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) {
                             return info.param.name;
                         });

TEST(Validation, RejectsUnknownCustomSoaDependencies) {
    TestContext ctx;
    auto parsed{analyze_source(ctx, R"(
      (table Data (column ids @NativeInt) (function reset @Void :dependencies (missing)))
      (export-cpp (header "Data.h" Data)))")};
    ASSERT_FALSE(parsed);
    EXPECT_EQ(ctx.diagnostics.kind(parsed.error()), DiagnosticKind::has_unknown_dependency);
}

TEST(Validation, RejectsInvalidPartialAppend) {
    using K = DiagnosticKind;
    auto const check = [](std::string_view function, K expected) {
        expect_invalid_schema(std::format(R"(
(table Child (column xs @Real))
(table Rows (column values @Real) (column nested @Child) {})
(export-cpp (header "Test.h" Child Rows)))",
                                          function),
                              expected);
    };

    check("(function append @U32 (parameter value @Real) :append-columns ())",
          K::append_columns_requires_one_column_per_parameter);
    check("(function append @U32 (parameter a @Real) (parameter b @Real) "
          ":append-columns (values values))",
          K::contains_duplicate_name);
    check("(function append @U32 (parameter value @Real) :append-columns (nested))",
          K::append_column_must_name_a_direct_array_member);
    check("(function append @U32 (parameter value (type-ref @Real :form reference)) "
          ":append-columns (values))",
          K::append_columns_parameters_must_be_passed_by_value_before_growth);
    check("(function append @Void :append-columns ())",
          K::append_columns_must_return_a_row_index_or_row_id);
    check("(view-function append @U32 :append-columns ())",
          K::append_columns_requires_an_owning_soa_function);

    for (auto const option :
         {":const true", ":static true", ":constexpr true", R"(:body ("return 0;"))"}) {
        check(std::format("(function append @U32 {} :append-columns ())", option),
              K::append_columns_requires_a_mutable_owner_function_without_a_body);
    }
}

TEST(Validation, RejectsInvalidCustomSoaFunctionDefinitions) {
    for (auto const function : {"class @Void :inline true",
                                "invalid_trailing_return @Void :trailing-return-type @I32",
                                "invalid_template @Void :template-parameters \" \t\"",
                                "invalid_requires @Void :requires \" \t\""}) {
        expect_invalid_export(std::format(R"((table FData (column values @I32) (function {}))
(export-cpp (header "Soa.h" :source "Soa.cpp" FData)))",
                                          function));
    }
}

using SoaFunctionNameCollision = testing::TestWithParam<InvalidSchemaTextCase>;

TEST_P(SoaFunctionNameCollision, RejectsGeneratedApiAndTypeNames) {
    expect_invalid_export(
        std::format(R"((table FData (column values @I32) (function {} @Void :inline true))
(export-cpp (header "Soa.h" :source "Soa.cpp" FData)))",
                    GetParam().value));
}

INSTANTIATE_TEST_SUITE_P(Validation,
                         SoaFunctionNameCollision,
                         testing::Values(InvalidSchemaTextCase{"Sort", "sort"},
                                         InvalidSchemaTextCase{"GetView", "view"},
                                         InvalidSchemaTextCase{"TypeName", "FData"}),
                         [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) {
                             return info.param.name;
                         });

TEST(Validation, RejectsOutOfLineFacadesWithoutSourceOutput) {
    expect_invalid_export(
        R"((facade FFacade @FTarget target :definitions-in-source true (method reset @Void))
(export-cpp (header "Facade.h" FFacade)))");
}

TEST(Validation, AllowsInlineFacadesInModulesWithSourceOutput) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx, R"((facade FFacade @FTarget target (method reset @Void))
(export-cpp (header "Facade.h" :source "Facade.cpp" FFacade)))")};
    EXPECT_TRUE(lower_graph(ctx, graph));
}

TEST(Validation, RejectsFacadeMethodsCollidingWithBind) {
    expect_invalid_export(R"((facade FFacade @FTarget target
    (method bind @Void (parameter target (type-ref @FTarget :form reference))))
(export-cpp (header "Facade.h" FFacade)))");
}

TEST(Validation, RejectsInvalidFacadeFriendAndMemberCollisions) {
    TestContext ctx;
    EXPECT_FALSE(analyze_source(
        ctx, R"((facade FFacade @FTarget target :friend-kind union (method reset @Void)))"));
    for (auto const body : {"target :friends (class) (method reset @Void)",
                            "bind (method reset @Void)",
                            "target (method target @Void)"}) {
        expect_invalid_export(std::format(
            R"((facade FFacade @FTarget {}) (export-cpp (header "Facade.h" FFacade)))", body));
    }
}

TEST(Validation, RejectsInvalidSettingsDefinitions) {
    for (auto const options :
         {"missing (control toggle)", "video (control choice)", "video (control custom)"}) {
        expect_rejected(std::format(R"(
(record VideoSettings (member vsync bool))
(record Preferences (member video @VideoSettings))
(export-cpp (header "Preferences.h" VideoSettings Preferences))
(settings-module settings :header "Settings.h" :source "Settings.cpp"
  :storage @Preferences
  (category video "Video")
  (setting vsync "VSync" :category {})))",
                                    options));
    }
}

TEST(Validation, NormalModuleReservesGeneratedNamesAcrossDeclarationKinds) {
    for (auto schema : {R"((table Foo (column values @I32)) (enum foo (value One))
                           (export-cpp (header "Mixed.h" Foo foo)))",
                        R"((table Foo (column values @I32)) (record foo (member value @I32))
                           (export-cpp (header "Mixed.h" Foo foo)))"}) {
        TestContext ctx;
        auto const graph{analyze_ok(ctx, schema)};
        EXPECT_FALSE(lower_graph(ctx, graph));
    }

    TestContext ctx;
    EXPECT_TRUE(lower_graph(ctx, analyze_ok(ctx, R"(
        (enum State (value One)) (record Snapshot (member value @I32))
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
        InvalidSchemaTextCase{"MissingType", "(table Rows (column xs @Real :equivalent-member x))"},
        InvalidSchemaTextCase{
            "MissingMember",
            "(external-type Pair) (table Rows :equivalent-type @Pair (column xs @Real "
            ":equivalent-accessor true))"},
        InvalidSchemaTextCase{
            "UnmappedMember",
            "(external-type Pair) (table Rows :equivalent-type @Pair (column xs @Real "
            ":equivalent-member x) (column ys @Real))"},
        InvalidSchemaTextCase{"ConstructorWithoutType",
                              "(table Rows :equivalent-constructor make_pair (column xs @Real))"}),
    [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) { return info.param.name; });

} // namespace
} // namespace lispb::cpp

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
