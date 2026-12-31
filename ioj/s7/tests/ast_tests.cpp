#include <ioj/s7/ast.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/sources.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace ioj::s7::tests {
TEST(S7SourcesTest, RetainsDistinctSnapshotsAcrossGrowth) {
    S7Sources sources;
    std::string const original{"a\0b", 3};
    auto const a{sources.files().register_path("a.scm")};
    auto const first{sources.insert(a, original)};
    ASSERT_TRUE(first);
    auto const first_view{sources.source(*first)};

    auto const empty{sources.insert(sources.files().register_path("empty.scm"), "")};
    auto const other{sources.insert(sources.files().register_path("b.scm"), original)};
    std::string const replacement(4096, 'x');
    auto const changed{sources.insert(a, replacement)};
    ASSERT_TRUE(empty && other && changed);

    EXPECT_EQ(sources.insert(a, original), *first);
    EXPECT_EQ(sources.size(), 4u);
    EXPECT_NE(*first, *other);
    EXPECT_EQ(sources.path(*first), "a.scm");
    ASSERT_EQ(sources.source(*first).data(), first_view.data());
    EXPECT_EQ(first_view, original);
    EXPECT_TRUE(sources.source(*empty).empty());
    EXPECT_EQ(sources.source(*other), original);
    EXPECT_EQ(sources.source(*changed), replacement);
}

TEST(SchemeAst, OwnsValuesAfterInterpreterAndSourceAreDestroyed) {
    Ast ast;
    {
        Interpreter interpreter;
        std::string source{
            "(list 'symbol :keyword \"text\" 9007199254740993 2/3 1.25 #t '() '(a (b)))"};
        auto result{interpreter.evaluate_ast(source)};
        ASSERT_TRUE(result);
        ast = std::move(*result);
    }

    auto moved{std::move(ast)};
    auto const values{moved.children(moved.root)};
    ASSERT_EQ(values.size(), 9u);
    EXPECT_EQ(moved.node(values[0]).kind, NodeKind::Symbol);
    EXPECT_EQ(moved.text(values[0]), "symbol");
    EXPECT_EQ(moved.node(values[1]).kind, NodeKind::Keyword);
    EXPECT_EQ(moved.text(values[1]), "keyword");
    EXPECT_EQ(moved.node(values[2]).kind, NodeKind::String);
    EXPECT_EQ(moved.text(values[2]), "text");
    EXPECT_EQ(moved.node(values[3]).kind, NodeKind::Integer);
    EXPECT_EQ(moved.integer(values[3]), INT64_C(9007199254740993));
    EXPECT_EQ(moved.node(values[4]).kind, NodeKind::Ratio);
    EXPECT_EQ(moved.ratio(values[4]).numerator, 2);
    EXPECT_EQ(moved.ratio(values[4]).denominator, 3);
    EXPECT_EQ(moved.node(values[5]).kind, NodeKind::Real);
    EXPECT_DOUBLE_EQ(moved.real(values[5]), 1.25);
    EXPECT_TRUE(moved.boolean(values[6]));
    EXPECT_TRUE(moved.children(values[7]).empty());
    auto const nested{moved.children(values[8])};
    ASSERT_EQ(nested.size(), 2u);
    EXPECT_EQ(moved.text(moved.children(nested[1])[0]), "b");
}

TEST(SchemeAst, MovesMixedVectorAndListPayloads) {
    Interpreter interpreter;
    auto original{interpreter.evaluate_ast(R"((vector 7 #f 1.5 2/3 "a" '(8 #t 2.5 3/4 "b")))")};
    ASSERT_TRUE(original);
    auto const moved{std::move(*original)};
    *original = Ast{};

    auto const outer{moved.children(moved.root)};
    ASSERT_EQ(outer.size(), 6U);
    auto const inner{moved.children(outer[5])};
    ASSERT_EQ(inner.size(), 5U);
    EXPECT_EQ(moved.integer(outer[0]), 7);
    EXPECT_EQ(moved.integer(inner[0]), 8);
    EXPECT_FALSE(moved.boolean(outer[1]));
    EXPECT_TRUE(moved.boolean(inner[1]));
    EXPECT_DOUBLE_EQ(moved.real(outer[2]), 1.5);
    EXPECT_DOUBLE_EQ(moved.real(inner[2]), 2.5);
    EXPECT_EQ(moved.ratio(outer[3]).numerator, 2);
    EXPECT_EQ(moved.ratio(inner[3]).numerator, 3);
    EXPECT_EQ(moved.ratio(outer[3]).denominator, 3);
    EXPECT_EQ(moved.ratio(inner[3]).denominator, 4);
    EXPECT_EQ(moved.text(outer[4]), "a");
    EXPECT_EQ(moved.text(inner[4]), "b");
}

struct InvalidAstCase {
    char const* name;
    std::string_view source;
    AstErrorCode code;
};

using InvalidSchemeAst = ::testing::TestWithParam<InvalidAstCase>;

TEST_P(InvalidSchemeAst, RejectsUnsupportedAndMalformedData) {
    Interpreter interpreter;
    auto const& test{GetParam()};
    auto const result{interpreter.evaluate_ast(test.source)};
    ASSERT_FALSE(result) << test.source;
    ASSERT_EQ(result.error().size(), 1u);
    auto const& error{result.error()[0]};
    EXPECT_EQ(error.code, test.code) << test.source;
    EXPECT_FALSE(error.node_path.empty());
    EXPECT_FALSE(error.message.empty());
    EXPECT_TRUE(interpreter.evaluate_ast("'(1 2)"));
}

constexpr InvalidAstCase invalid_ast_cases[]{
    {"Procedure", "(lambda () 1)", AstErrorCode::UnsupportedValue},
    {"Matrix", "(make-vector (list 2 2))", AstErrorCode::UnsupportedValue},
    {"ImproperList", "'(1 . 2)", AstErrorCode::ImproperList},
    {"CyclicTail", "(let ((x (list 1))) (set-cdr! x x) x)", AstErrorCode::CyclicStructure},
    {"CyclicHead", "(let ((x (list 1))) (set-car! x x) x)", AstErrorCode::CyclicStructure},
    {"EvaluationFailure", "(error 'test \"bad source\")", AstErrorCode::EvaluationFailed}};
INSTANTIATE_TEST_SUITE_P(SchemeAst,
                         InvalidSchemeAst,
                         ::testing::ValuesIn(invalid_ast_cases),
                         [](auto const& info) { return info.param.name; });

TEST(SchemeAst, AcceptsSharedAcyclicLists) {
    Interpreter interpreter;
    auto const result{interpreter.evaluate_ast("(let ((tail (list 'x))) (cons tail tail))")};
    ASSERT_TRUE(result);
    auto const values{result->children(result->root)};
    ASSERT_EQ(values.size(), 2u);
    EXPECT_EQ(result->text(result->children(values[0])[0]), "x");
    EXPECT_EQ(result->text(values[1]), "x");
}

TEST(SchemeAst, EnforcesLimitsAtBoundaries) {
    Interpreter interpreter;
    auto limits{
        AstLimits{.max_depth = 1, .max_nodes = 3, .max_child_indices = 2, .max_text_bytes = 2}};
    EXPECT_TRUE(interpreter.evaluate_ast("'(a b)", limits));
    for (auto const source : {"'((a))", "'(a b c)", "\"abc\""}) {
        auto const result{interpreter.evaluate_ast(source, limits)};
        ASSERT_FALSE(result);
        EXPECT_EQ(result.error()[0].code, AstErrorCode::LimitExceeded);
    }
    auto const depth_error{interpreter.evaluate_ast("'((a))", limits)};
    ASSERT_FALSE(depth_error);
    EXPECT_EQ(depth_error.error().front().message, "AST nesting depth limit exceeded (maximum 1)");
    EXPECT_EQ(depth_error.error().front().node_path, "$[0][0]");

    limits.max_nodes = 2;
    auto const node_error{interpreter.evaluate_ast("'(a b)", limits)};
    ASSERT_FALSE(node_error);
    EXPECT_EQ(node_error.error().front().message, "AST node limit exceeded (maximum 2)");
    EXPECT_EQ(node_error.error().front().node_path, "$[1]");
    EXPECT_TRUE(interpreter.evaluate_ast("'(a)", limits));
    limits.max_nodes = 0;
    EXPECT_FALSE(interpreter.evaluate_ast("'()", limits));
}

TEST(SchemeAst, PreservesEmbeddedNullsInStrings) {
    Interpreter interpreter;
    auto const result{interpreter.evaluate_ast("(string #\\a (integer->char 0) #\\b)")};
    ASSERT_TRUE(result);
    EXPECT_EQ(result->text(result->root), std::string_view("a\0b", 3));
}
}
