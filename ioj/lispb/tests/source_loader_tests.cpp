#include "schema_sources.h"
#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/error_or.h>

#include <gtest/gtest.h>

#include <source_location>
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

    mutable TestContext ctx;
  private:
    std::string source_;
};

class SourceLoaderTest : public testing::Test {
  protected:
    SchemaSource files_;
};

TEST_F(SourceLoaderTest, DirectEvaluatedAndMacroInitializersAgree) {
    files_.write_root(R"(
(defmacro rounded () '(+ 16777216f32 1e0f32))
(define rounded-value (rounded))
      (record values
          (member decimal-count i32 :default 010)
          (member binary-count i32 :default -0b1010)
          (member direct real :default 16777217f32)
          (member evaluated real :default (+ 16777216f32 1e0f32))
          (member generated real :default (rounded))
          (member defined real :default rounded-value)
          (member wide double :default 16777217f64)
          (member exponential double :default +1e3))

(export-cpp (header "Records.h" values))
)");
    auto const analyzed{files_.load_ok()};

    auto const output{render_ok(files_.ctx, analyzed).contents[0]};
    expect_contains_all(output,
                        {"std::int32_t decimal_count{10};",
                         "std::int32_t binary_count{-10",
                         "float direct{16777216.0f};",
                         "float evaluated{16777216.0f};",
                         "float generated{16777216.0f};",
                         "float defined{16777216.0f};",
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
    auto const source{std::string{R"((export-cpp (header "Test.h" value)))"} + GetParam().source};
    auto const parsed{analyze_source(ctx, source)};
    EXPECT_FALSE(parsed && lower_graph(ctx, *parsed));
}

INSTANTIATE_TEST_SUITE_P(
    SourceLoader,
    SourceLoaderInvalidRecord,
    testing::Values(
        InvalidSourceCase{"StatementInitializer",
                          R"((record value (member x i32 :default #cpp{0; int injected}cpp#)))"},
        InvalidSourceCase{"QuotedInteger", R"((record value (member x i32 :default "7")))"},
        InvalidSourceCase{"IntegerOverflow",
                          R"((record value (member x i32 :default 2147483648)))"},
        InvalidSourceCase{"ReversedMixedBounds",
                          R"((record value (member x double))
            (export-s7 (value (field x :minimum 9007199254740993 :maximum 9007199254740992.0))))"},
        InvalidSourceCase{"WrongRawTag", R"((record value (member x i32 :default #s7{1}s7#)))"}),
    [](auto const& info) { return info.param.name; });

class SourceLoaderInvalidDeclaration : public testing::TestWithParam<InvalidSourceCase> {};

TEST_P(SourceLoaderInvalidDeclaration, RejectsInvalidSyntax) {
    TestContext ctx;
    auto const source{GetParam().source};
    EXPECT_FALSE(analyze_source(ctx, source));
}

TEST_F(SourceLoaderTest, NormalModuleRejectsCrossKindGeneratedCppNameCollision) {
    files_.write_root(R"(
(enum item2
    (value one))
  (table item-2
    (column items i32))

(export-cpp (header "Mixed.h" item2 item-2))
)");

    EXPECT_FALSE(check_export(files_.ctx, files_.load_ok()));
}

TEST_F(SourceLoaderTest, PreservesMappedIntegerSpellings) {
    files_.write_root(R"(
(integer-scalar engine-integer :signed true :bit-width 32) (export-cpp (map engine-integer "int32" :header "EngineInteger.h")) (record values
          (member signed-value i32)
          (member unsigned-value u16)
          (member engine-value engine-integer))

(export-cpp (header "Values.h" values))
)");
    auto const output{render_ok(files_.ctx, files_.load_ok()).contents[0]};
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
                             "(packed-record value :invalid-value -1 (member value "
                             "u8))"}),
                         [](auto const& info) { return info.param.name; });

INSTANTIATE_TEST_SUITE_P(
    EnumOptions,
    SourceLoaderInvalidDeclaration,
    testing::Values(InvalidSourceCase{"EnumBackingType", "(enum state std::uint8_t (value idle))"},
                    InvalidSourceCase{"NonListHelpers",
                                      R"((enum state :helpers traits (value idle :value 0)))"}),
    [](auto const& info) { return info.param.name; });

TEST_F(SourceLoaderTest, RejectsOpaqueInitializers) {
    files_.write_root(R"schema(
(enum state
    (value invalid :value "static_cast<uint8>(1)"))

(export-cpp (header "Enums.h" state))
)schema");
    EXPECT_FALSE(files_.load());
}

TEST_F(SourceLoaderTest, RejectsRawLiteralForOrdinaryTextField) {
    files_.write_root("(export-cpp (header #cpp{Generated.h}cpp# foo))");

    EXPECT_FALSE(files_.load());
}

} // namespace
} // namespace lispb::cpp
