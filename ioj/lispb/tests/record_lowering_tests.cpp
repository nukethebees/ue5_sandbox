#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/generator.h>
#include <lispb/semantic_model.h>
#include <lispb/type_graph.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <format>
#include <string>
#include <string_view>

namespace lispb::cpp {
using lispb::test_support::expect_contains_all;
namespace {

TEST(RecordLowering, EmitsInterleavedPostsInsideTheirTargetInEncounterOrder) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(record Alpha)
(record Beta)
(export-cpp
  (post Alpha #cpp{int first;}cpp#)
  (post Beta #cpp{int middle;}cpp#)
  (header "Records.h" Alpha Beta)
  (post Alpha #cpp{int last;}cpp#))
)"))};
    auto const& output{files.front().content};
    auto const body = [&](std::string_view name) {
        auto const start{output.find('{', output.find(name))};
        auto const end{output.find('}', start)};
        return std::string_view{output}.substr(start, end - start);
    };

    auto const alpha{body("Alpha")};
    auto const beta{body("Beta")};
    ASSERT_TRUE(alpha.contains("last"));
    EXPECT_LT(alpha.find("first"), alpha.find("last"));
    EXPECT_FALSE(alpha.contains("middle"));
    EXPECT_TRUE(beta.contains("middle"));
    EXPECT_FALSE(beta.contains("first"));
    EXPECT_FALSE(beta.contains("last"));
}

TEST(RecordLowering, ResolvesSchemeArrayKeysBeforeEmission) {
    for (auto name : {"not valid", "Second"}) {
        TestContext ctx;
        auto const analyzed{
            analyze_source(ctx,
                           std::format(R"((export-cpp (header "Inputs.h" Bindings Mapping))
 (enum-array Bindings :index Mapping :value NativeInt (projections (s7 :tag "bindings")))
 (enum Mapping :enum-array true (value First :serialized-name "{}") (value Second)))",
                                       name))};
        ASSERT_FALSE(analyzed);
        EXPECT_EQ(ctx.diagnostics.kind(analyzed.error()),
                  std::string_view{name} == "Second" ? DiagnosticKind::duplicate_s7_field_name
                                                     : DiagnosticKind::invalid_s7_field_name);
    }
}

TEST(RecordLowering, KeepsAuthoredGroupOrderForPackedAndInlineFields) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
 (export-cpp (header "Records.h" Flags Config))
  (packed-record Flags (member ready bool) (member active bool)
   (group State active ready))
  (record Config (member flags Flags :inline-members true) (member count NativeInt)
   (group Values count ready active)))")};
    auto const files{render_ok(ctx, analyzed)};
    auto const& header{files.front().content};
    auto const state{header.find("struct State")};
    auto const values{header.find("struct Values")};
    ASSERT_NE(state, std::string::npos);
    ASSERT_NE(values, std::string::npos);
    EXPECT_LT(header.find(" active;", state), header.find(" ready;", state));
    EXPECT_LT(header.find(" count;", values), header.find(" ready;", values));
    EXPECT_LT(header.find(" ready;", values), header.find(" active;", values));
    EXPECT_NE(header.find(" active;", values), std::string::npos);
}

TEST(RecordLowering, GeneratesUniqueConstructorsAndPreservesSpecialForms) {
    TestContext ctx;
    auto analyzed{analyze_ok(ctx, R"(
      (s7-constructors "constructors.scm")
      (record First (projections (s7 :tag "shared")))
      (record Second (projections (s7 :tag "second")))
      (record Special (projections (s7 :tag "special" :constructor false))))")};
    auto const output{
        scheme_constructors(ctx.diagnostics, analyzed.graph, analyzed.semantic).value()};
    EXPECT_TRUE(output.contains("(export second shared)"));
    EXPECT_TRUE(output.contains("(define shared (ioj-constructor :shared"));
    EXPECT_TRUE(output.contains("(define second (ioj-constructor :second"));
    EXPECT_TRUE(output.contains("(ioj-constructor :special"));
    EXPECT_FALSE(output.contains("(define special "));
}

TEST(RecordLowering, EnumArrayUsesResolvedSerializedNamesInBothProjections) {
    TestContext ctx;
    auto analyzed{analyze_ok(ctx, R"(
      (export-cpp (header "Inputs.h" (namespace ioj Bindings Mapping)))
        (enum-array Bindings :index Mapping :value NativeInt
          (projections (s7 :tag "bindings")))
        (enum Mapping :enum-array true
          (value Pause :serialized-name "General.Pause" :groups (general))
          (value Boost :serialized-name "Flight.Boost")))")};

    auto const constructors{
        scheme_constructors(ctx.diagnostics, analyzed.graph, analyzed.semantic).value()};
    EXPECT_TRUE(constructors.contains(
        "(define bindings (ioj-constructor :bindings #(:General.Pause :Flight.Boost) #f))"));

    auto const files{render_ok(ctx, analyzed)};
    ASSERT_EQ(files.size(), 1u);
    expect_contains_all(files.front().content,
                        {"using Bindings = EnumArray<int, Mapping>",
                         "RecordSchema<Bindings>",
                         "EnumArrayProjection<Mapping>",
                         R"("General.Pause", "Flight.Boost")"});
}

TEST(RecordLowering, PackedAccessorIncludesItsExternalEnumHeader) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(enum Key (value First))
(packed-record Flags (member ready bool :enum-accessor (Key First)))
(export-cpp (header "Keys.h" Key) (header "Fields.h" Flags))
)")};
    auto const files{render_ok(ctx, analyzed)};
    auto const header{std::ranges::find_if(
        files, [](auto const& file) { return file.path.filename() == "Fields.h"; })};
    ASSERT_NE(header, files.end());
    EXPECT_TRUE(header->content.contains("#include \"Keys.h\""));
}

TEST(RecordLowering, PackedAccessorRequiresAnEnumWithACppOwner) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(export-cpp (header "Fields.h" Flags))
(enum Key (value First))
(packed-record Flags (member ready bool :enum-accessor (Key First)))
)")};
    auto const output{check_export(ctx, analyzed)};
    ASSERT_FALSE(output);
    EXPECT_EQ(ctx.diagnostics.kind(output.error()), DiagnosticKind::missing_cpp_owner);
}

TEST(RecordLowering, RejectsUnknownAndDuplicateEnumAccessorKeys) {
    for (auto const key : {"Key Missing", "Missing First", "Key First", "Key Alias"}) {
        TestContext ctx;
        auto analyzed{analyze_source(ctx,
                                     std::format(R"(
            (export-cpp (header "Fields.h" Key Flags))
              (enum Key
                (value First :value -3) (value Alias :value -3))
              (record Flags
                (member a bool :enum-accessor (Key First))
                (member b bool :enum-accessor ({}))))",
                                                 key))};
        EXPECT_FALSE(analyzed && render_graph(ctx, *analyzed)) << key;
    }
}

class InvalidConstructorTags : public testing::TestWithParam<char const*> {};

TEST_P(InvalidConstructorTags, RejectsUnsafeAndConflictingConstructorTags) {
    TestContext ctx;
    auto analyzed{analyze_ok(ctx, GetParam())};
    EXPECT_FALSE(scheme_constructors(ctx.diagnostics, analyzed.graph, analyzed.semantic));
}

INSTANTIATE_TEST_SUITE_P(RecordLowering,
                         InvalidConstructorTags,
                         testing::Values(R"((record Bad (projections (s7 :tag "a) (bad"))))",
                                         R"((record First (projections (s7 :tag "shared")))
           (record Second (projections (s7 :tag "shared" :constructor false))))",
                                         R"((record First (projections (s7 :tag "expr")))
           (record Second (projections (s7 :tag "copy-with"))))"));

class InvalidRecordDeclaration : public testing::TestWithParam<char const*> {};

TEST_P(InvalidRecordDeclaration, RejectsDeclaration) {
    TestContext ctx;
    EXPECT_FALSE(lower_graph(ctx, analyze_ok(ctx, GetParam())));
}

INSTANTIATE_TEST_SUITE_P(
    SettingsBindingsAndConstrainedNames,
    InvalidRecordDeclaration,
    testing::Values(R"((record Config :constraint-policy example::policy) (record ConfigValue)
    (export-cpp (header "Records.h" Config ConfigValue)))",
                    R"((record Config :generate-member-names true (member member_names NativeInt))
    (export-cpp (header "Records.h" Config)))",
                    R"((record member_names :generate-member-names true)
    (export-cpp (header "Records.h" member_names)))"));

TEST(RecordLowering, RejectsDuplicateFieldsDuringAnalysis) {
    TestContext ctx;
    auto const analyzed{
        analyze_source(ctx, "(record Record (member value Real) (member value Real))")};
    ASSERT_FALSE(analyzed);
    EXPECT_EQ(ctx.diagnostics.kind(analyzed.error()), DiagnosticKind::record_has_ambiguous_field);
}

TEST(RecordLowering, RejectsZeroCountDuringAnalysis) {
    TestContext ctx;
    auto const analyzed{analyze_source(ctx, "(record Record (member values Real :count 0))")};
    ASSERT_FALSE(analyzed);
    EXPECT_EQ(ctx.diagnostics.kind(analyzed.error()),
              DiagnosticKind::count_must_be_greater_than_zero);
}

TEST(RecordLowering, ConstructorSelectsFlattenedFieldsWithoutReorderingSlots) {
    TestContext ctx;
    auto analyzed{analyze_ok(ctx, R"(
      (export-cpp (header "Records.h" Flags Config))
        (packed-record Flags (member Is-Active bool))
        (record Config
          (member flags Flags :inline-members true :default #cpp{}cpp#)
          (member count NativeInt :default 5)
          (member limit NativeInt :default 10)
          (constructor limit Is_Active)
          (projections (s7 :tag "config"))))")};
    auto const output{
        scheme_constructors(ctx.diagnostics, analyzed.graph, analyzed.semantic).value()};
    EXPECT_TRUE(output.contains("#(:Is-Active :count :limit) #f (vector #f (lambda () 5) #f)"));
}

TEST(RecordLowering, RecordSchemaMetadataDoesNotRequireReaderDependencies) {
    auto const render{[](std::string_view const options) {
        TestContext ctx;
        auto const analyzed{
            analyze_ok(ctx,
                       std::format(R"((export-cpp (header "Records.h" (namespace example Config)))
                (record Config (member max_speed Real :default 2.) {}))",
                                   options))};
        auto const output{render_ok(ctx, analyzed)};
        return output;
    }};
    auto const ordinary{render("")};
    auto const reader{render("(projections (s7 :tag config))")};
    ASSERT_EQ(ordinary.size(), 1u);
    EXPECT_FALSE(ordinary.front().content.contains("RecordSchema"));
    EXPECT_FALSE(reader.front().content.contains("s7/record_reader.h"));
}

class InvalidRecordReader : public testing::TestWithParam<char const*> {};

TEST_P(InvalidRecordReader, RejectsInvalidProjectionsFieldsAndBounds) {
    TestContext ctx;
    auto const analyzed{analyze_source(
        ctx, std::format(R"((export-cpp (header "Records.h" Config)) {})", GetParam()))};
    EXPECT_FALSE(analyzed && lower_graph(ctx, *analyzed));
}

INSTANTIATE_TEST_SUITE_P(
    RecordLowering,
    InvalidRecordReader,
    testing::Values(
        "(record Config (member Max-Speed NativeInt) (member Max_Speed NativeInt) (projections "
        "(s7 :tag config)))",
        "(record Config (projections (s7)))",
        "(record Config (projections (s7 :tag a) (s7 :tag b)))",
        "(enum Config (value A) (projections (s7 :tag key)))",
        "(record Config (constructor))",
        "(record Config (member x NativeInt (s7 :exclude true)))",
        "(record Config (constructor) (constructor) (projections (s7 :tag a)))",
        "(record Config (member x NativeInt) (constructor x x) (projections (s7 :tag a)))",
        "(record Config (constructor missing) (projections (s7 :tag a)))",
        R"((record Config (member x NativeInt (s7 :exclude true)) (constructor x)
                         (projections (s7 :tag a))))",
        R"((record Config (member x NativeInt :default #cpp{}cpp#) (constructor)
                         (projections (s7 :tag a))))",
        R"((record Config (member x NativeInt :default 'default)
                         (projections (s7 :tag a))))",
        R"((record Config (member x NativeInt :default 1) (constructor)
                         (projections (s7 :tag a :positional true))))",
        R"((record Config (member value NativeInt :minimum 4 :maximum 2)
            (projections (s7 :tag config))))",
        R"((record Config (member value NativeInt :minimum "1;bad")
            (projections (s7 :tag config))))",
        R"((record Config (member value NativeInt :minimum -9223372036854775809)
            (projections (s7 :tag config))))"));

TEST(RecordLowering, AllowsEmptyAndNonemptyRecords) {
    TestContext ctx;
    auto record = [&](std::string_view members) {
        return analyze_ok(ctx,
                          R"((export-cpp (header "Records.h" Record)) (record Record )" +
                              std::string{members} + ")");
    };
    EXPECT_TRUE(lower_graph(ctx, record("(member value Real)")));
    auto const files{render_ok(ctx, record(""))};
    ASSERT_EQ(files.size(), 1U);
    EXPECT_TRUE(files.front().content.contains("struct Record"));
}

TEST(RecordLowering, ForwardDeclaresMutuallyReferringPointerRecords) {
    TestContext ctx;
    auto analyzed{analyze_ok(ctx, R"(
        (export-cpp (header "Records.h" First Second))
        (record First (member next (type-ref Second :form pointer)))
        (record Second (member next (type-ref First :form pointer))))")};
    auto const files{render_ok(ctx, analyzed)};
    auto const& output{files.front().content};
    expect_contains_all(output,
                        {"struct First;", "struct Second;", "Second* next;", "First* next;"});
}

TEST(RecordLowering, ForwardDeclarationsMatchGeneratedRecordKindsAndExcludeAliasesAndExternals) {
    TestContext ctx;
    std::string source{
        R"((export-cpp (header "Kinds.h" Uses Record Tag Packed Values Alias))
        (external-type External) (external-type Table) (export-cpp (map External "External") (map Table "Table"))
        (record Uses )"};
    for (auto const name : {"Record", "Packed", "Table", "Values", "Alias", "Tag", "External"}) {
        source += "(member p" + std::string{name} + " (type-ref " + name + R"( :form pointer)))";
    }
    source += R"()
        (record Record)
        (enum Tag (value Value))
        (packed-record Packed :bits 8 (member value U8))
        (table Values (column xs Real) (column ys Real))
        (integer-scalar Alias :signed false :minimum 0 :maximum 255 :bit-width 8))";
    auto analyzed{analyze_ok(ctx, source)};
    auto const files{render_ok(ctx, analyzed)};
    auto const& output{files.front().content};
    for (auto const name : {"Record", "Packed", "Values"}) {
        EXPECT_NE(output.find(std::string{"struct "} + name + ";"), std::string::npos) << name;
    }
    for (auto const name : {"Tag", "External"}) {
        EXPECT_EQ(output.find(std::string{"struct "} + name + ";"), std::string::npos) << name;
    }
    EXPECT_TRUE(output.contains("struct Alias;"));
}

} // namespace
} // namespace lispb::cpp
