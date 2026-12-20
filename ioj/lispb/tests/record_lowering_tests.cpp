#include "../src/s7_export.h"
#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/type_graph.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

namespace lispb::cpp {
using lispb::test_support::expect_contains_all;
namespace {

TEST(RecordLowering, EmitsInterleavedPostsInsideTheirTargetInEncounterOrder) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(record alpha)
(record beta)
(export-cpp
  (post alpha #cpp{int first;}cpp#)
  (post beta #cpp{int middle;}cpp#)
  (header "Records.h" alpha beta)
  (post alpha #cpp{int last;}cpp#))
)"))};
    auto const& output{files.contents[0]};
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
    for (auto name : {"not valid", "second"}) {
        TestContext ctx;
        auto const analyzed{
            analyze_source(ctx,
                           std::format(R"((export-cpp (header "Inputs.h" bindings mapping))
 (enum-array bindings :index mapping :value i32)
 (export-s7 bindings)
 (enum mapping :enum-array true (value first :serialized-name "{}") (value second)))",
                                       name))};
        ASSERT_FALSE(analyzed);
        EXPECT_EQ(ctx.diagnostics.kind(analyzed.error()),
                  std::string_view{name} == "second" ? DiagnosticKind::DuplicateS7FieldName
                                                     : DiagnosticKind::InvalidS7FieldName);
    }
}

TEST(RecordLowering, EmitsPositionalAndNamedConstructors) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
      (export-s7 :constructors "constructors.scm")
      (record first (member x i32) (member y i32))
      (record second (member active bool :default 'default) (constructor 'all))
      (export-s7 (first :form 'positional) second))")};

    auto const output{
        scheme_constructors(ctx.diagnostics, analyzed.graph, analyzed.exports).value()};
    expect_contains_all(output,
                        {"(define first (ioj-constructor :first #(:x :y) #t))",
                         "(define second (ioj-constructor :second #(:active) #f))"});
}

TEST(RecordLowering, RestrictsSignaturesOnlyWhenGeneratingSchemeConstructors) {
    for (auto const members : {"(member x i32) (member y i32) (constructor y x)",
                               "(member x i32 :default 1) (constructor)"}) {
        SCOPED_TRACE(members);
        TestContext ctx;
        auto const analyzed{analyze_ok(ctx,
                                       std::format(R"(
            (record config {}) (export-s7 config)
            (export-cpp (header "Records.h" config)))",
                                                   members))};
        EXPECT_FALSE(render_ok(ctx, analyzed).paths.empty());

        auto const result{scheme_constructors(ctx.diagnostics, analyzed.graph, analyzed.exports)};
        ASSERT_FALSE(result);
        EXPECT_EQ(ctx.diagnostics.kind(result.error()), DiagnosticKind::UnsupportedS7Constructor);
        EXPECT_TRUE(ctx.diagnostics.message(result.error()).contains("config"));
    }
}

TEST(RecordLowering, EnumArrayUsesResolvedSerializedNamesInBothExports) {
    TestContext ctx;
    auto analyzed{analyze_ok(ctx, R"(
      (export-cpp (header "Inputs.h" (namespace ioj bindings mapping)))
        (enum-array bindings :index mapping :value i32)
 (export-s7 bindings)
        (enum mapping :enum-array true
          (value pause :serialized-name "General.Pause" :groups (general))
          (value boost :serialized-name "Flight.Boost")))")};

    auto const constructors{
        scheme_constructors(ctx.diagnostics, analyzed.graph, analyzed.exports).value()};
    EXPECT_TRUE(constructors.contains(
        "(define bindings (ioj-constructor :bindings #(:General.Pause :Flight.Boost) #f))"));

    auto const files{render_ok(ctx, analyzed)};
    ASSERT_EQ(files.paths.size(), 1u);
    expect_contains_all(files.contents[0],
                        {"using Bindings = EnumArray<std::int32_t, Mapping>",
                         "RecordSchema<Bindings>",
                         "EnumArrayProjection<Mapping>",
                         R"("General.Pause", "Flight.Boost")"});
}

TEST(RecordLowering, PackedAccessorIncludesItsExternalEnumHeader) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(enum key (value first))
(packed-record flags (member ready bool :enum-accessor (key first)))
(export-cpp (header "Keys.h" key) (header "Fields.h" flags))
)")};
    auto const files{render_ok(ctx, analyzed)};
    auto const header{std::ranges::find_if(
        files.paths, [](auto const& path) { return path.filename() == "Fields.h"; })};
    ASSERT_NE(header, files.paths.end());
    auto const index{static_cast<std::size_t>(header - files.paths.begin())};
    EXPECT_TRUE(files.contents[index].contains("#include \"Keys.h\""));
}

TEST(RecordLowering, PackedAccessorRequiresAnEnumWithACppOwner) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(export-cpp (header "Fields.h" flags))
(enum key (value first))
(packed-record flags (member ready bool :enum-accessor (key first)))
)")};
    auto const output{check_export(ctx, analyzed)};
    ASSERT_FALSE(output);
    EXPECT_EQ(ctx.diagnostics.kind(output.error()), DiagnosticKind::MissingCppOwner);
}

TEST(RecordLowering, RejectsUnknownAndDuplicateEnumAccessorKeys) {
    for (auto const key : {"key missing", "missing first", "key first", "key alias"}) {
        TestContext ctx;
        auto analyzed{analyze_source(ctx,
                                     std::format(R"(
            (export-cpp (header "Fields.h" key flags))
              (enum key
                (value first :value -3) (value alias :value -3))
              (packed-record flags
                (member a bool :enum-accessor (key first))
                (member b bool :enum-accessor ({}))))",
                                                 key))};
        EXPECT_FALSE(analyzed && render_graph(ctx, *analyzed)) << key;
    }
}

TEST(RecordLowering, RejectsReservedConstructorName) {
    TestContext ctx;
    auto analyzed{analyze_ok(ctx, "(record copy-with) (export-s7 copy-with)")};
    EXPECT_FALSE(scheme_constructors(ctx.diagnostics, analyzed.graph, analyzed.exports));
}

TEST(RecordLowering, RejectsMemberNamesCollision) {
    TestContext ctx;
    auto const analyzed{
        analyze_ok(ctx, R"((record config :generate-member-names true (member member-names i32))
    (export-cpp (header "Records.h" config)))")};
    EXPECT_FALSE(lower_graph(ctx, analyzed));
}

TEST(RecordLowering, RejectsDuplicateFieldsDuringAnalysis) {
    TestContext ctx;
    auto const analyzed{
        analyze_source(ctx, "(record record (member value real) (member value real))")};
    ASSERT_FALSE(analyzed);
    EXPECT_EQ(ctx.diagnostics.kind(analyzed.error()), DiagnosticKind::RecordHasAmbiguousField);
}

TEST(RecordLowering, RecordSchemaMetadataDoesNotRequireReaderDependencies) {
    auto const render{[](std::string_view const options) {
        TestContext ctx;
        auto const analyzed{
            analyze_ok(ctx,
                       std::format(R"((export-cpp (header "Records.h" (namespace example config)))
                (record config (member max-speed real :default 2.)) {})",
                                   options))};
        return render_ok(ctx, analyzed);
    }};
    auto const ordinary{render("")};
    auto const reader{render("(export-s7 config)")};
    ASSERT_EQ(ordinary.paths.size(), 1u);
    EXPECT_FALSE(ordinary.contents[0].contains("RecordSchema"));
    EXPECT_FALSE(reader.contents[0].contains("s7/record_reader.h"));
}

class InvalidRecordReader : public testing::TestWithParam<char const*> {};

TEST_P(InvalidRecordReader, RejectsInvalidExportsFieldsAndBounds) {
    TestContext ctx;
    auto const analyzed{analyze_source(
        ctx, std::format(R"((export-cpp (header "Records.h" config)) {})", GetParam()))};
    EXPECT_FALSE(analyzed && lower_graph(ctx, *analyzed));
}

INSTANTIATE_TEST_SUITE_P(RecordLowering,
                         InvalidRecordReader,
                         testing::Values("(record config) (export-s7 config config)",
                                         "(enum config (value a)) (export-s7 config)",
                                         "(record config (member x i32) (constructor))",
                                         "(record config (constructor) (constructor))",
                                         "(record config (member x i32) (constructor x x))",
                                         "(record config (constructor missing))",
                                         R"((record config (member value i32))
            (export-s7 (config (field value :minimum 4 :maximum 2))))",
                                         R"((record config (member value i32))
            (export-s7 (config (field value :minimum "1;bad"))))",
                                         R"((record config (member value i32))
            (export-s7 (config (field value :minimum -9223372036854775809))))"));

TEST(RecordLowering, AllowsEmptyAndNonemptyRecords) {
    TestContext ctx;
    auto record = [&](std::string_view members) {
        return analyze_ok(ctx,
                          R"((export-cpp (header "Records.h" record)) (record record )" +
                              std::string{members} + ")");
    };
    EXPECT_TRUE(lower_graph(ctx, record("(member value real)")));
    auto const files{render_ok(ctx, record("(constructor)"))};
    ASSERT_EQ(files.paths.size(), 1U);
    EXPECT_TRUE(files.contents[0].contains("struct Record"));
}

} // namespace
} // namespace lispb::cpp
