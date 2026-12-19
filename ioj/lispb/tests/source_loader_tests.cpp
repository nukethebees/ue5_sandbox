#include "schema_sources.h"
#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"
#include <ioj/expected.h>

#include <lispb/generated_file.h>
#include <lispb/generator.h>

#include <gtest/gtest.h>

#include <string>
#include <utility>

namespace lispb::cpp {
using lispb::test_support::expect_contains_all;
namespace {

class SchemaSource {
  public:
    void write_root(std::string source) { source_ = std::move(source); }
    auto load() const -> ErrorOr<AnalyzedSchema> { return analyze_source(ctx, source_); }
    auto load_ok(std::source_location location = std::source_location::current()) const
        -> AnalyzedSchema {
        return require_success(ctx.diagnostics, load(), location);
    }
    auto check_cpp() const -> ErrorOr<CppExport> {
        auto analyzed{load()};
        if (!analyzed) {
            return ioj::err<ErrorOr<CppExport>>(analyzed.error());
        }
        return check_export(ctx, *analyzed);
    }

    mutable TestContext ctx;
  private:
    std::string source_;
};

class SourceLoaderTest : public testing::Test {
  protected:
    SchemaSource files_;
};

TEST(SchemaAnalysis, RejectsUnknownGroupAndColumnReferencesRegardlessOfExport) {
    for (auto const source : {"(record Owner (member value Real) (group Values missing))",
                              "(table Owner (column values Real) (function append U32 (parameter "
                              "value Real) :append-columns (missing)))",
                              "(table Owner (column values Real) (function first Real :body "
                              "#cpp{return $column(missing)[0];}cpp#))"}) {
        SCOPED_TRACE(source);
        TestContext ctx;
        EXPECT_FALSE(analyze_source(ctx, source));
        EXPECT_FALSE(
            analyze_source(ctx, std::string{source} + R"((export-cpp (header "Test.h" Owner)))"));
    }
}

TEST_F(SourceLoaderTest, GeneratesCppAndS7DefaultsAfterFrontendDestruction) {
    files_.write_root(R"(
(external-type point (s7 :default #s7{#(0 0)}s7#)) (export-cpp (map point "Point" :header "Point.h")) (record Config
          (member id NativeInt)
          (member max_count NativeInt :default (+ 2 3))
          (member position point :default 'default)
          (member native NativeInt :default #cpp{}cpp#)
          (projections (s7 :tag "config")))

(export-cpp (header "Records.h" Config))
)");
    auto analyzed{files_.load_ok()};

    auto const constructors{require_success(
        files_.ctx.diagnostics,
        scheme_constructors(files_.ctx.diagnostics, analyzed.graph, analyzed.semantic))};
    expect_contains_all(
        constructors,
        {"#(:id :max-count :position :native)", "(vector #f (lambda () 5) (lambda () #(0 0)) #f)"});
    auto const files{render_ok(files_.ctx, analyzed)};
    expect_contains_all(files.front().content,
                        {"int id;", "int max_count{5};", "Point position{};", "int native{};"});
}

TEST_F(SourceLoaderTest, DirectEvaluatedAndMacroInitializersAgree) {
    files_.write_root(R"(
(defmacro rounded () `,(+ 16777216f32 1e0f32))
      (record Values
          (member decimal_count NativeInt :default 010)
          (member binary_count NativeInt :default -0b1010)
          (member direct Real :default 16777217f32)
          (member evaluated Real :default (+ 16777216f32 1e0f32))
          (member generated Real :default (rounded))
          (member wide Double :default 16777217f64)
          (member exponential Double :default +1e3))

(export-cpp (header "Records.h" Values))
)");
    auto const analyzed{files_.load_ok()};

    auto const output{render_ok(files_.ctx, analyzed).front().content};
    expect_contains_all(output,
                        {"int decimal_count{10};",
                         "int binary_count{-10",
                         "float direct{16777216.0f};",
                         "float evaluated{16777216.0f};",
                         "float generated{16777216.0f};",
                         "double wide{16777217.0};",
                         "double exponential{1000.0};"});
}

struct InvalidSourceCase {
    char const* name;
    char const* source;
};

class SourceLoaderInvalidRecord : public testing::TestWithParam<InvalidSourceCase> {};

TEST_P(SourceLoaderInvalidRecord, RejectsInvalidDeclaration) {
    TestContext ctx;
    auto const source{std::string{R"((export-cpp (header "Test.h" Value)))"} + GetParam().source};
    auto const parsed{analyze_source(ctx, source)};
    EXPECT_FALSE(parsed && lower_graph(ctx, *parsed));
}

INSTANTIATE_TEST_SUITE_P(
    SourceLoader,
    SourceLoaderInvalidRecord,
    testing::Values(
        InvalidSourceCase{
            "StatementInitializer",
            R"((record Value (member x NativeInt :default #cpp{0; int injected}cpp#)))"},
        InvalidSourceCase{"QuotedInteger", R"((record Value (member x NativeInt :default "7")))"},
        InvalidSourceCase{"IntegerOverflow",
                          R"((record Value (member x I32 :default 2147483648)))"},
        InvalidSourceCase{
            "ReversedMixedBounds",
            R"((record Value (member x Double :minimum 9007199254740993 :maximum 9007199254740992.0)))"},
        InvalidSourceCase{"WrongRawTag",
                          R"((record Value (member x NativeInt :default #s7{1}s7#)))"},
        InvalidSourceCase{"MemberMethodNameCollision",
                          R"((record Value (member x NativeInt) (function x NativeInt)))"},
        InvalidSourceCase{"DuplicateMethod",
                          R"((record Value (function read NativeInt) (function read NativeInt)))"}),
    [](auto const& info) { return info.param.name; });

TEST_F(SourceLoaderTest, RecordParameterDefaultsRejectCompleteDefinitionCycles) {
    for (auto const& schema : {
             R"(
(record A (function inspect Void
                 (parameter value (type-ref B :const true :form reference) :default #cpp{{}}cpp#)))
               (record B (function inspect Void
                 (parameter value (type-ref A :const true :form reference) :default #cpp{{}}cpp#)))

(export-cpp (header "Values.h" A B))
)",
             R"(
(record A (function consume Void (parameter value B :default #cpp{{}}cpp#)))

(export-cpp (header "First.h" (namespace first A)))
               (record B (function consume Void (parameter value A :default #cpp{{}}cpp#)))

(export-cpp (header "Second.h" (namespace second B)))
)"}) {
        files_.write_root(schema);
        auto const failure_result{files_.check_cpp()};
        ASSERT_FALSE(failure_result);
        auto const message{files_.ctx.diagnostics.message(failure_result.error())};
        EXPECT_TRUE(message.contains("complete-definition dependency cycle")) << message;
    }
}

TEST_F(SourceLoaderTest, RecordMethodSignaturesRejectCompleteDefinitionCycles) {
    files_.write_root(R"(
(record A (function make B :body ("return {};")))
      (record B (function make A :body ("return {};")))

(export-cpp (header "Values.h" A B))
)");
    {
        auto const failure_result{files_.check_cpp()};
        ASSERT_FALSE(failure_result);
        auto const message{files_.ctx.diagnostics.message(failure_result.error())};
        EXPECT_TRUE(message.contains("complete-definition dependency cycle"));
        EXPECT_TRUE(message.contains("A -> B -> A"));
    }
    files_.write_root(R"(
(record A (function make B :body ("return {};")))

(export-cpp (header "First.h" (namespace first A)))
      (record B (member a A))

(export-cpp (header "Second.h" (namespace second B)))
)");
    {
        auto const failure_result{files_.check_cpp()};
        ASSERT_FALSE(failure_result);
        auto const message{files_.ctx.diagnostics.message(failure_result.error())};
        EXPECT_TRUE(message.contains("complete-definition dependency cycle"));
        EXPECT_TRUE(message.contains("first::A -> second::B -> first::A"));
    }
}

class SourceLoaderInvalidDeclaration : public testing::TestWithParam<InvalidSourceCase> {};

TEST_P(SourceLoaderInvalidDeclaration, RejectsInvalidSyntax) {
    TestContext ctx;
    auto const source{GetParam().source};
    EXPECT_FALSE(analyze_source(ctx, source));
}

TEST_F(SourceLoaderTest, NormalModuleRejectsCrossKindGeneratedCppNameCollision) {
    files_.write_root(R"(
(enum f_data
    (value One))
  (table FData
    (column items I32))

(export-cpp (header "Mixed.h" f_data FData))
)");

    EXPECT_FALSE(check_export(files_.ctx, files_.load_ok()));
}

TEST_F(SourceLoaderTest, NativeIntegerSpellingsPreserveExplicitExternalTypes) {
    files_.write_root(R"(
(external-type engine_integer) (export-cpp (map engine_integer "int32" :header "EngineInteger.h")) (record Values
          (member signed_value I32)
          (member unsigned_value U16)
          (member engine_value engine_integer))

(export-cpp (header "Values.h" Values))
)");
    auto const output{render_ok(files_.ctx, files_.load_ok()).front().content};
    expect_contains_all(output,
                        {"#include <cstdint>",
                         "std::int32_t signed_value",
                         "std::uint16_t unsigned_value",
                         "int32 engine_value",
                         "#include \"EngineInteger.h\""});
}

INSTANTIATE_TEST_SUITE_P(PackedRecords,
                         SourceLoaderInvalidDeclaration,
                         testing::Values(InvalidSourceCase{
                             "NegativeInvalidValue",
                             "(packed-record Value :bits 8 :invalid-value -1 (member value "
                             "U8))"}),
                         [](auto const& info) { return info.param.name; });

INSTANTIATE_TEST_SUITE_P(
    EnumOptions,
    SourceLoaderInvalidDeclaration,
    testing::Values(InvalidSourceCase{"EnumBackingType", "(enum State std::uint8_t (value Idle))"},
                    InvalidSourceCase{"CppStorage",
                                      "(enum State (value Idle) (projections (cpp :storage U8)))"},
                    InvalidSourceCase{
                        "AutoStorage",
                        "(integer-scalar Index :bit-width 24 (projections (cpp :storage Auto)))"},
                    InvalidSourceCase{"NonListHelpers",
                                      R"((enum State :helpers traits (value Idle :value 0)))"}),
    [](auto const& info) { return info.param.name; });

TEST_F(SourceLoaderTest, RejectsOpaqueInitializers) {
    files_.write_root(R"schema(
(enum State
    (value Invalid :value "static_cast<uint8>(1)"))

(export-cpp (header "Enums.h" State))
)schema");
    EXPECT_FALSE(files_.load());
}

TEST_F(SourceLoaderTest, AcceptsEmptyCppBodyAndRejectsWrongRawTag) {
    files_.write_root(R"(
(table FData
    (function empty Void :body #cpp{}cpp#))

(export-cpp (header "Generated.h" FData))
)");
    files_.load_ok();

    auto const file{files_.ctx.sources.add("test.lispb", R"(
(export-cpp (header "Generated.h" FData))

  (table FData
    (function wrong bool :body #hlsl{return 0;}hlsl#))
)")};
    auto const failure_result{analyze_module_source(files_.ctx, file)};
    ASSERT_FALSE(failure_result);
    auto const message{files_.ctx.diagnostics.message(failure_result.error())};
    EXPECT_TRUE(message.contains("body requires a #cpp raw literal; got #hlsl"));
    auto const rendered{files_.ctx.diagnostics.render(files_.ctx.sources, files_.ctx.expansions)};
    ASSERT_EQ(rendered.size(), 1u);
    EXPECT_TRUE(rendered.front().contains("test.lispb:5:32"));
}

TEST_F(SourceLoaderTest, RejectsRawLiteralForOrdinaryTextField) {
    files_.write_root("(export-cpp (header #cpp{Generated.h}cpp# Foo))");

    EXPECT_FALSE(files_.load());
}

TEST_F(SourceLoaderTest, ReadOnlyViewFunctionRejectsMutableReceiver) {
    files_.write_root(R"(
(table Rows
    (column values Real)
    (view-function read Real :const false :body #cpp{return 0;}cpp#))

(export-cpp (header "Api.h" Rows))
)");
    auto const failure_result{files_.load()};
    ASSERT_FALSE(failure_result);
    auto const message{files_.ctx.diagnostics.message(failure_result.error())};
    EXPECT_TRUE(message.contains("view-function must be const"));
}

} // namespace
} // namespace lispb::cpp
