#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"
#include <ioj/expected.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace single_allocation_tests {
using lispb::TestContext;
using lispb::cpp::parse_ok;
using lispb::cpp::parse_test_manifest;
using lispb::cpp::render_ok;
using lispb::cpp::render_test_manifest;
using lispb::test_support::expect_contains_all;
using lispb::test_support::expect_contains_none;

auto generated_headers(std::span<lispb::cpp::GeneratedFile const> files) -> std::string {
    std::string headers;
    for (auto const& file : files) {
        if (file.path.extension() == ".h") {
            headers += file.content;
        }
    }
    return headers;
}

TEST(SingleAllocationSoa, OrdinarySchemasGenerateNativeOwnersAndViews) {
    TestContext ctx;
    auto const files{render_ok(ctx, parse_ok(ctx, R"(
        (external-type LocalToken) (external-type NestedToken) (external-type ForeignToken) (external-type LocalBase)
        (export-cpp (map LocalToken "example::Token") (map NestedToken "example::sub::Token")
                    (map ForeignToken "other::Token") (map LocalBase "example::Base")
                    (header "Native.h" (namespace example WorldAABBs IDs HTTPServer Child Rows)))
          (table WorldAABBs (column xs @Real))
          (table IDs (column values @U32))
          (table HTTPServer (column values @U32))
          (table Child (column xs @Real))
          (table Rows
            (column ids @I32)
            (column nested @Child)
            (column local_types @LocalToken)
            (column nested_types @NestedToken)
            (column foreign_types @ForeignToken)
            (column shadowed_types @LocalBase)))"))};
    auto const output{generated_headers(files)};
    expect_contains_all(output,
                        {"namespace world_aabbs",
                         "namespace ids",
                         "namespace http_server",
                         "namespace rows",
                         "other::Token",
                         "struct CompactView",
                         "struct CompactConstView"});
    EXPECT_FALSE(output.contains("struct DataPointers"));
}

auto schemas() -> std::string {
    return R"(
        (export-cpp (header "Test.h" :source "Test.cpp" Child Rows))
        (table Child (column small @U8) (column wide @Aligned256))
        (table Rows
          (column ids @I32)
          (column nested @Child)))";
}

auto render(TestContext& ctx, std::string_view declarations) -> lispb::ErrorOr<std::string> {
    using Result = lispb::ErrorOr<std::string>;
    auto parsed{parse_test_manifest(ctx, declarations)};
    if (!parsed) {
        return ioj::err<Result>(parsed.error());
    }
    auto files{render_test_manifest(ctx, *parsed)};
    if (!files) {
        return ioj::err<Result>(files.error());
    }
    return ioj::ok<Result>(generated_headers(*files));
}

TEST(SingleAllocationSoa, ExpandsNestedAndRepeatedReferencesAcrossLines) {
    TestContext ctx;
    auto const headers{lispb::require_success(ctx.diagnostics, render(ctx, R"(
 (export-cpp (header "Test.h" Child Rows))
 (table Child (column xs @Real))
 (table Rows (column nested @Child) (column ys @Real)
  (view-function sum @Real :body ("auto x = $column(nested.xs)[0];"
  "return x + $column(ys)[0] + $column(nested.xs)[1];"))))"))};
    expect_contains_all(
        headers,
        {"auto x = this->nested().xs()[0];", "return x + this->ys()[0] + this->nested().xs()[1];"});
}

TEST(SingleAllocationSoa, AuthoredRowFunctionsSuppressAutomaticOverloads) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
    struct Case {
        std::string_view function;
        bool owner_operations;
        bool view_operations;
    };
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    for (auto const& test :
         {Case{"(function set @Void (parameter value @Real) :body (\"\"))", false, true},
          Case{"(function add @Void (parameter value @Real) :body (\"\"))", true, true},
          Case{"(mutable-view-function set @Void (parameter value @Real) :body (\"\"))",
               true,
               false}}) {
        SCOPED_TRACE(test.function);
        TestContext ctx;
        auto const output{
            render(ctx,
                   R"((export-cpp (header "Test.h" Rows)) (table Rows (column values @Real) )" +
                       std::string{test.function} + ")")
                .value()};
        EXPECT_EQ(output.contains("OwnerRowOperations<"), test.owner_operations);
        EXPECT_EQ(output.contains("ViewRowOperations<"), test.view_operations);
    }
}

auto changed(std::string_view from, std::string_view to) -> std::string {
    auto source{schemas()};
    auto const position{source.find(from)};
    EXPECT_NE(position, std::string::npos);
    source.replace(position, from.size(), to);
    return source;
}

TEST(SingleAllocationSoa, RejectsEmptyDeclaration) {
    TestContext ctx;
    EXPECT_FALSE(render(ctx, R"((table Rows) (export-cpp (header "Test.h" Rows)))"));
}

TEST(SingleAllocationSoa, ParsesPopulatedAndEmptyAppendColumns) {
    TestContext ctx;
    auto manifest{parse_ok(ctx, R"(
        (export-cpp (header "Test.h" Rows))
          (table Rows
            (column values @Real)
            (function append @U32 (parameter value @Real) :append-columns (values))
            (function append_empty @U32 :append-columns ())))")};
    auto const& options{manifest.declarations.functions.append_columns};
    ASSERT_EQ(options.size(), 2U);
    ASSERT_TRUE(options[0]);
    ASSERT_TRUE(options[1]);
    EXPECT_EQ(options[0]->size(), 1U);
    EXPECT_TRUE(options[1]->empty());
}

class InvalidPartialAppend : public testing::TestWithParam<char const*> {};

TEST_P(InvalidPartialAppend, RejectsDeclaration) {
    TestContext ctx;
    EXPECT_FALSE(render(ctx,
                        std::string{"(export-cpp (header \"Test.h\" Child Rows)) (table Child "
                                    "(column xs @Real)) (table Rows (column values "
                                    "float) (column nested @Child) "} +
                            GetParam() + ")"));
}

INSTANTIATE_TEST_SUITE_P(
    SingleAllocationSoa,
    InvalidPartialAppend,
    testing::Values(
        "(function append @NativeInt (parameter value @Real) :append-columns ())",
        ("(function append @NativeInt (parameter a @Real) (parameter b @Real) :append-columns "
         "(values "
         "values))"),
        "(function append @NativeInt (parameter value @Real) :append-columns (missing))",
        "(function append @NativeInt (parameter value @Real) :append-columns (nested))",
        "(function append @NativeInt :const true :append-columns ())",
        "(function append @NativeInt :static true :append-columns ())",
        "(function append @NativeInt :constexpr true :append-columns ())",
        "(function append @NativeInt :body (\"return 0;\") :append-columns ())",
        "(function append @Void :append-columns ())",
        ("(function append @NativeInt (parameter value (type-ref @Real :const true :form "
         "reference)) "
         ":append-columns (values))"),
        "(view-function append @NativeInt :append-columns ())"));

struct InvalidSoaMutation {
    std::string_view from;
    std::string_view to;
};

class InvalidSoaMember : public testing::TestWithParam<InvalidSoaMutation> {};

TEST_P(InvalidSoaMember, RejectsDeclaration) {
    auto const& test{GetParam()};
    SCOPED_TRACE(test.to);
    TestContext ctx;
    EXPECT_FALSE(render(ctx, changed(test.from, test.to)));
}

INSTANTIATE_TEST_SUITE_P(
    FlatteningAndGeneratedNames,
    InvalidSoaMember,
    testing::Values(
        InvalidSoaMutation{"small", "validate"},
        InvalidSoaMutation{"(column small @U8) (column wide @Aligned256)", "(column cycle @Rows)"},
        InvalidSoaMutation{"(column ids @I32)", "(column ids @I32) (column nested_small @I32)"},
        InvalidSoaMutation{"ids", "trailing_"}));

class InvalidSoaDeclaration : public testing::TestWithParam<std::string> {};

TEST_P(InvalidSoaDeclaration, RejectsDeclaration) {
    TestContext ctx;
    EXPECT_FALSE(render(ctx, GetParam()));
}

INSTANTIATE_TEST_SUITE_P(
    GeneratedNameCollisions,
    InvalidSoaDeclaration,
    testing::Values(
        "(export-cpp (header \"Test.h\" Counts)) (table Counts (column column_count "
        "std::uint32_t))",
        "(export-cpp (header \"Test.h\" Counts Rows)) (table Counts (column count @U32))"
        "(table Rows (column column @Counts))",
        "(export-cpp (header \"Test.h\" Rows rows)) (table Rows (column value @Real)) (table rows "
        "(column value @Real))",
        "(export-cpp (header \"Test.h\" FooBar Foo_Bar)) (table FooBar (column value @Real)) "
        "(table Foo_Bar (column value @Real))"));

TEST(SingleAllocationSoa, AllowsNonconflictingOwnerAndMemberNames) {
    auto const succeeds{[](std::string_view source) {
        TestContext ctx;
        return render(ctx, source).has_value();
    }};
    EXPECT_TRUE(succeeds(
        R"((export-cpp (header "Test.h" Rows RowsView)) (table Rows (column value @Real)) (table RowsView (column value @Real)))"));
    auto source{schemas()};
    for (auto position{source.find("Child")}; position != std::string::npos;
         position = source.find("Child", position)) {
        source.replace(position, 5, "SingleRowsStorage");
        position += 17;
    }
    EXPECT_TRUE(succeeds(source));
    EXPECT_TRUE(
        succeeds(changed("(column ids @I32)", "(column ids @I32) (column layout_start @I32)")));
    EXPECT_TRUE(
        succeeds(changed("(column ids @I32)", "(column ids @I32) (column col_layout @I32)")));
}

class ConflictingSoaModuleDeclaration : public testing::TestWithParam<char const*> {};

TEST_P(ConflictingSoaModuleDeclaration, RejectsSharedViewTypeCollisions) {
    TestContext ctx;
    auto const manifest{parse_ok(ctx,
                                 std::string{R"(
        (table Rows (column values @Real))
        (export-cpp (header "Owner.h" (namespace example Rows))
                    (header "Collision.h" (namespace example::rows )"} +
                                     GetParam() + "))) (record " + GetParam() + ")")};
    EXPECT_FALSE(render_test_manifest(ctx, manifest));
}

INSTANTIATE_TEST_SUITE_P(SingleAllocationSoa,
                         ConflictingSoaModuleDeclaration,
                         testing::Values("CompactView", "Pointers", "Columns"));

TEST(SingleAllocationSoa, FlattensMultipleLevelsAndRepeatedNestedSchemas) {
    TestContext ctx;
    auto const output{render(ctx, R"(
        (export-cpp (header "Test.h" Child Rows Grandparent))
        (table Child (column small @U8) (column wide @Aligned256))
        (table Rows (column ids @I32) (column nested @Child))
        (table Grandparent
          (column first @Rows)
          (column second @Rows)))")
                          .value()};
    expect_contains_all(output, {"first_nested_wide_column{", "second_nested_wide_column{"});
    expect_contains_all(output,
                        {"// Columns (2 logical, 6 physical):",
                         "// first:",
                         "//   nested:",
                         "//     wide: Aligned256"});
    expect_contains_none(
        output, {"last_column()", "GrandparentView_first", "GrandparentView_second_nested"});
    expect_contains_all(output, {"rows::Schema", "child::Schema", "second_nested_view.wide()"});
}

TEST(SingleAllocationSoa, PreservesCommonApiInSchemaNamespace) {
    TestContext ctx;
    auto const files{render_ok(ctx, parse_ok(ctx, R"(
        (export-cpp (header "Api.h" :source "Api.cpp" LogicalRows))
          (table LogicalRows
            :export-specifier ROWS_API :using-declarations ("Value = float")
            (column values @Real)
            (function first @Real :const true :body #cpp{return $column(values)[0];}cpp#)
            (function external_first @Real :const true :definition-in-source true
              :body #cpp{return $column(values)[0];}cpp#)
            (mutable-view-function clear_first @Void :body #cpp{$column(values)[0] = 0;}cpp#)
            (view-function read_first @Real :const true :body #cpp{return $column(values)[0];}cpp#)))"))};
    auto const header{generated_headers(files)};
    ASSERT_EQ(files.at(1).path, "Api.cpp");
    auto const& implementation{files.at(1).content};
    expect_contains_all(header,
                        {"struct ROWS_API LogicalRows",
                         "namespace logical_rows",
                         "struct ROWS_API CompactView",
                         "struct ROWS_API CompactConstView",
                         "using Value = float;",
                         "read_first() const",
                         "clear_first()"});
    EXPECT_FALSE(header.contains("$column("));
    EXPECT_TRUE(implementation.contains("LogicalRows::external_first() const"));
}

INSTANTIATE_TEST_SUITE_P(
    UnknownLogicalColumns,
    InvalidSoaDeclaration,
    testing::Values(R"((export-cpp (header "Test.h" Rows)) (table Rows (column values @Real)
        (function broken @Real :body #cpp{return $column(missing)[0];}cpp#)))"));

}
