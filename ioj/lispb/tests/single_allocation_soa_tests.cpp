#include "test_context.h"
#include "test_utilities.h"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace single_allocation_tests {
using lispb::TestContext;
using lispb::cpp::analyze_ok;
using lispb::cpp::analyze_source;
using lispb::cpp::render_graph;
auto schemas() -> std::string {
    return R"(
        (export-cpp (header "Test.h" Child Rows))
        (table Child (column small U8) (column wide U64))
        (table Rows
          (column ids I32)
          (column nested Child)))";
}

auto compiles(TestContext& ctx, std::string_view declarations) -> bool {
    auto parsed{analyze_source(ctx, declarations)};
    return parsed && render_graph(ctx, *parsed);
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
    EXPECT_FALSE(compiles(ctx, R"((table Rows) (export-cpp (header "Test.h" Rows)))"));
}

struct InvalidSoaMutation {
    std::string_view from;
    std::string_view to;
};

class InvalidSoaMember : public testing::TestWithParam<InvalidSoaMutation> {};

TEST_P(InvalidSoaMember, RejectsDeclaration) {
    auto const& test{GetParam()};
    SCOPED_TRACE(test.to);
    TestContext ctx;
    EXPECT_FALSE(compiles(ctx, changed(test.from, test.to)));
}

INSTANTIATE_TEST_SUITE_P(FlatteningAndGeneratedNames,
                         InvalidSoaMember,
                         testing::Values(InvalidSoaMutation{"small", "validate"},
                                         InvalidSoaMutation{"(column small U8) (column wide U64)",
                                                            "(column cycle Rows)"},
                                         InvalidSoaMutation{
                                             "(column ids I32)",
                                             "(column ids I32) (column nested_small I32)"},
                                         InvalidSoaMutation{"ids", "trailing_"}));

class InvalidSoaDeclaration : public testing::TestWithParam<std::string> {};

TEST_P(InvalidSoaDeclaration, RejectsDeclaration) {
    TestContext ctx;
    EXPECT_FALSE(compiles(ctx, GetParam()));
}

INSTANTIATE_TEST_SUITE_P(
    GeneratedNameCollisions,
    InvalidSoaDeclaration,
    testing::Values(
        "(export-cpp (header \"Test.h\" Counts)) (table Counts (column column_count "
        "U32))",
        "(export-cpp (header \"Test.h\" Counts Rows)) (table Counts (column count U32))"
        "(table Rows (column column Counts))",
        "(export-cpp (header \"Test.h\" Rows rows)) (table Rows (column value Real)) (table rows "
        "(column value Real))",
        "(export-cpp (header \"Test.h\" FooBar Foo_Bar)) (table FooBar (column value Real)) "
        "(table Foo_Bar (column value Real))"));

TEST(SingleAllocationSoa, AllowsNonconflictingOwnerAndMemberNames) {
    auto const succeeds{[](std::string_view source) {
        TestContext ctx;
        return compiles(ctx, source);
    }};
    EXPECT_TRUE(succeeds(
        R"((export-cpp (header "Test.h" Rows RowsView)) (table Rows (column value Real)) (table RowsView (column value Real)))"));
    auto source{schemas()};
    for (auto position{source.find("Child")}; position != std::string::npos;
         position = source.find("Child", position)) {
        source.replace(position, 5, "SingleRowsStorage");
        position += 17;
    }
    EXPECT_TRUE(succeeds(source));
    EXPECT_TRUE(
        succeeds(changed("(column ids I32)", "(column ids I32) (column layout_start I32)")));
    EXPECT_TRUE(succeeds(changed("(column ids I32)", "(column ids I32) (column col_layout I32)")));
}

class ConflictingSoaModuleDeclaration : public testing::TestWithParam<char const*> {};

TEST_P(ConflictingSoaModuleDeclaration, RejectsSharedViewTypeCollisions) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx,
                                std::string{R"(
        (table Rows (column values Real))
        (export-cpp (header "Owner.h" (namespace example Rows))
                    (header "Collision.h" (namespace example::rows )"} +
                                    GetParam() + "))) (record " + GetParam() + ")")};
    EXPECT_FALSE(render_graph(ctx, graph));
}

INSTANTIATE_TEST_SUITE_P(SingleAllocationSoa,
                         ConflictingSoaModuleDeclaration,
                         testing::Values("CompactView", "Pointers", "Columns"));

}
