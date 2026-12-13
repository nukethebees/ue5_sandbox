#include <ioj/levels/authoring/level_parser.h>

#include <gtest/gtest.h>

namespace ioj::levels::authoring::tests {
TEST(NativeLevelParser, ParsesOwnedAstWithoutLinkingTheInterpreter) {
    s7::Ast ast;
    ast.text_bytes = "levelfixture";
    ast.nodes = {
        {.kind = s7::NodeKind::Vector, .offset = 0, .count = 2},
        {.kind = s7::NodeKind::Keyword, .offset = 0, .count = 5},
        {.kind = s7::NodeKind::Symbol, .offset = 5, .count = 7},
    };
    ast.child_indices = {1, 2};
    auto const result{parse_level(ast, ast.root)};
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error().front().code, DiagnosticCode::InvalidType);
}
}
