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

TEST(SchemaAnalysis, RejectsUnknownGroupReferencesRegardlessOfExport) {
    auto const source{"(record Owner (member value Real) (group Values missing))"};
    TestContext ctx;
    EXPECT_FALSE(analyze_source(ctx, source));
    EXPECT_FALSE(
        analyze_source(ctx, std::string{source} + R"((export-cpp (header "Test.h" Owner)))"));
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
                          R"((record Value (member x NativeInt :default #s7{1}s7#)))"}),
    [](auto const& info) { return info.param.name; });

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

TEST_F(SourceLoaderTest, RejectsRawLiteralForOrdinaryTextField) {
    files_.write_root("(export-cpp (header #cpp{Generated.h}cpp# Foo))");

    EXPECT_FALSE(files_.load());
}

} // namespace
} // namespace lispb::cpp
