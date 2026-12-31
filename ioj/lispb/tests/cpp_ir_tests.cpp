#include "text_expectations.h"
#include <ioj/strings.h>

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_kind.h>
#include <lispb/cpp/name_origin.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>

#include <gtest/gtest.h>

#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace lispb::cpp {
namespace {

struct CppIRTest : testing::Test {
    auto render(std::vector<NodeId> body) -> ErrorOr<std::string> {
        FunctionDefinition function;
        function.name = ir.name("example");
        function.return_type = types.standard_types().void_;
        function.implementation.body = std::move(body);

        CppRenderer renderer{ir, diagnostics};
        return renderer.render({.nodes = {ir.include_dependencies(), ir.add_function(function)}})
            .transform([&](auto range) { return std::string{renderer.output().view(range)}; });
    }

    auto render_expressions(std::initializer_list<Expr> expressions) -> ErrorOr<std::string> {
        std::vector<NodeId> body;
        for (auto const expression : expressions) {
            body.push_back(ir.expr_stmt(expression));
        }

        return render(std::move(body));
    }

    ioj::Strings strings;
    Diagnostics diagnostics{strings};
    CppTypes types{strings};
    CppIR ir{strings, types};
};

TEST_F(CppIRTest, RendersExplicitBlankLines) {
    auto const u32{types.standard_types().u32};
    auto const point{ir.add_record({.name = ir.name("Point"),
                                    .children = {ir.instance_member(u32, "x"),
                                                 ir.blank_line(),
                                                 ir.instance_member(u32, "y")}})};
    auto const type{types.named("Point")};
    auto const local{ir.variable(type, "p", ir.init_list({ir.literal(1u), ir.literal(2u)}))};
    auto const function{ir.add_function({
        .name = ir.name("example"),
        .return_type = type,
        .kind = FunctionKind::trailing_return,
        .implementation = {.body = {local, ir.blank_line(), ir.return_stmt(ir.name("p"))}},
    })};

    CppRenderer renderer{ir, diagnostics};
    auto const output{renderer.render({.nodes = {point, ir.blank_line(), function}})};
    ASSERT_TRUE(output);
    test_support::expect_contains_all(renderer.output().view(*output),
                                      {"std::uint32_t x;\n\nstd::uint32_t y;",
                                       "};\n\nauto example() -> Point {",
                                       "Point p{1, 2};\n\nreturn p;"});
}

TEST_F(CppIRTest, RendersBinaryPrecedenceAndAssociativity) {
    using enum BinaryOperator;
    auto const a{ir.named("a")};
    auto const b{ir.named("b")};
    auto const c{ir.named("c")};
    auto const greater{ir.binary(Greater, a, b)};
    auto const quotient{ir.binary(Divide, a, b)};
    auto const assignment{ir.binary(Assign, a, b)};

    auto const output{render_expressions({
        ir.binary(Add, a, ir.binary(Multiply, b, c)),
        ir.binary(Modulo, ir.binary(Subtract, a, b), c),
        ir.binary(Greater, ir.binary(Add, a, b), c),
        ir.binary(Equal, greater, c),
        ir.binary(Divide, quotient, c),
        ir.binary(Divide, a, ir.binary(Divide, b, c)),
        ir.binary(Assign, a, ir.binary(Assign, b, c)),
        ir.binary(Assign, assignment, c),
        ir.template_call(ir.name("choose"), {greater}, {greater}),
    })};
    ASSERT_TRUE(output);
    test_support::expect_contains_all(*output,
                                      {
                                          "a + b * c;",
                                          "(a - b) % c;",
                                          "a + b > c;",
                                          "a > b == c;",
                                          "a / b / c;",
                                          "a / (b / c);",
                                          "a = b = c;",
                                          "(a = b) = c;",
                                          "choose<(a > b)>(a > b);",
                                      });
}

TEST_F(CppIRTest, RendersPrefixOperators) {
    using enum UnaryOperator;
    auto const a{ir.named("a")};
    auto const sum{ir.binary(BinaryOperator::Add, a, ir.named("b"))};

    auto const output{render_expressions({
        ir.unary(Negate, ir.unary(Negate, a)),
        ir.unary(AddressOf, a),
        ir.unary(LogicalNot, sum),
        ir.unary(PrefixDecrement, a),
        ir.unary(Dereference, ir.named("ptr")),
    })};
    ASSERT_TRUE(output);
    test_support::expect_contains_all(*output, {"-(-a);", "&a;", "!(a + b);", "--a;", "*ptr;"});
}

TEST_F(CppIRTest, RendersSizeAndAlignmentWithDependencies) {
    auto const packet{types.named("net::Packet", {"packet.h"})};
    auto const buffer{types.named("io::Buffer", {"buffer.h"})};
    auto const packet_header{strings.intern("packet.h")};
    EXPECT_EQ(packet, types.named("net::Packet", {packet_header}));
    EXPECT_EQ(types.named("net::Packet"), types.named("net::Packet", {}));
    EXPECT_EQ(types.intern("auto"), types.intern("auto", {}));

    std::string const long_header(4096, 'a');
    auto const packet_spelling{types.spelling(packet)};
    auto const header_text{strings.view(packet_header)};
    auto const extended{
        types.named(packet_spelling.as_view(), {long_header, header_text.as_view(), long_header})};
    EXPECT_EQ(types.spelling(extended), "net::Packet");
    auto const headers{types.dependencies(extended)};
    ASSERT_EQ(headers.size(), 3u);
    EXPECT_EQ(headers[0], strings.intern(long_header));
    EXPECT_EQ(headers[1], packet_header);
    EXPECT_EQ(headers[2], headers[0]);

    auto const size{ir.size_of(packet)};
    auto const alignment{ir.align_of(buffer)};

    for (auto const query : {size, alignment}) {
        EXPECT_EQ(ir.expression_type(query), types.standard_types().size_t);
    }

    auto const output{render_expressions({ir.binary(BinaryOperator::Add, size, alignment)})};
    ASSERT_TRUE(output);
    test_support::expect_contains_all(*output,
                                      {
                                          "#include \"packet.h\"",
                                          "#include \"buffer.h\"",
                                          "sizeof(net::Packet) + alignof(io::Buffer);",
                                      });
    EXPECT_FALSE(output->contains("#include <cstddef>"));
}

TEST_F(CppIRTest, SortsAndDeduplicatesEmbeddedIncludesByGroup) {
    auto const first{ir.name("first", {"z.h", "set", "a.h", "map"})};
    auto const second{ir.name("second", {"a.h", "map", "z.h", "set"})};
    auto const output{render_expressions({ir.call(first), ir.call(second)})};
    ASSERT_TRUE(output);

    auto const begin{output->find("#include")};
    ASSERT_NE(begin, std::string::npos);
    auto const end{output->find('\n', output->rfind("#include"))};
    EXPECT_EQ(output->substr(begin, end - begin),
              "#include \"a.h\"\n#include \"z.h\"\n\n#include <map>\n#include <set>");
}

TEST_F(CppIRTest, RendersAndTraversesIfElseBranches) {
    auto const item{types.named("data::Item", NameOrigin::global)};
    auto const local{ir.variable("int", "data")};
    auto const first{ir.variable(item, "value")};
    auto const second{ir.variable(item, "value")};
    auto const fallback{ir.expr_stmt(ir.call(ir.name("fallback", {"fallback.h"})))};
    auto const branch{ir.if_stmt(
        ir.named("ready"), ir.save_nodes({local, first}), ir.save_nodes({second, fallback}))};

    std::vector<NodeId> children;
    ir.for_each_child(branch, [&](NodeId child) { children.push_back(child); });
    EXPECT_EQ(children, (std::vector<NodeId>{local, first, second, fallback}));

    auto const output{
        render({branch, ir.if_stmt(ir.named("done"), ir.save_nodes({ir.return_stmt()}))})};
    ASSERT_TRUE(output);
    test_support::expect_contains_all(
        *output,
        {
            "#include \"fallback.h\"",
            "if (ready) {\nint data{};\n::data::Item value{};\n} else {\ndata::Item "
            "value{};\nfallback();\n}",
            "if (done) {\nreturn;\n}",
        });
}

}
}
