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
        (export-cpp (header "Test.h" child rows))
        (table child (column small u8) (column wide u64))
        (table rows
          (column ids i32)
          (column nested child)))";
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
    EXPECT_FALSE(compiles(ctx, R"((table rows) (export-cpp (header "Test.h" rows)))"));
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
                                         InvalidSoaMutation{"(column small u8) (column wide u64)",
                                                            "(column cycle rows)"},
                                         InvalidSoaMutation{
                                             "(column ids i32)",
                                             "(column ids i32) (column nested-small i32)"},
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
        "(export-cpp (header \"Test.h\" counts)) (table counts (column column-count "
        "u32))",
        "(export-cpp (header \"Test.h\" counts rows)) (table counts (column count u32))"
        "(table rows (column column counts))",
        "(export-cpp (header \"Test.h\" rows2 rows-2)) (table rows2 (column value real)) (table "
        "rows-2 "
        "(column value real))",
        "(export-cpp (header \"Test.h\" item2 item-2)) (table item2 (column value real)) "
        "(table item-2 (column value real))"));

TEST(SingleAllocationSoa, AllowsNonconflictingOwnerAndMemberNames) {
    auto const succeeds{[](std::string_view source) {
        TestContext ctx;
        return compiles(ctx, source);
    }};
    EXPECT_TRUE(succeeds(
        R"((export-cpp (header "Test.h" rows rows-view)) (table rows (column value real)) (table rows-view (column value real)))"));
    auto source{schemas()};
    for (auto position{source.find("child")}; position != std::string::npos;
         position = source.find("child", position)) {
        source.replace(position, 5, "single-rows-storage");
        position += 19;
    }
    EXPECT_TRUE(succeeds(source));
    EXPECT_TRUE(
        succeeds(changed("(column ids i32)", "(column ids i32) (column layout-start i32)")));
    EXPECT_TRUE(succeeds(changed("(column ids i32)", "(column ids i32) (column col-layout i32)")));
}

class ConflictingSoaModuleDeclaration : public testing::TestWithParam<char const*> {};

TEST_P(ConflictingSoaModuleDeclaration, RejectsSharedViewTypeCollisions) {
    TestContext ctx;
    auto const graph{analyze_ok(ctx,
                                std::string{R"(
        (table rows (column values real))
        (export-cpp (header "Owner.h" (namespace example rows))
                    (header "Collision.h" (namespace example::rows )"} +
                                    GetParam() + "))) (record " + GetParam() + ")")};
    EXPECT_FALSE(render_graph(ctx, graph));
}

INSTANTIATE_TEST_SUITE_P(SingleAllocationSoa,
                         ConflictingSoaModuleDeclaration,
                         testing::Values("compact-view", "pointers", "columns"));

}
