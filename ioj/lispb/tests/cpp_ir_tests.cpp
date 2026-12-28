#include "text_expectations.h"

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_kind.h>
#include <lispb/cpp/integer_type.h>
#include <lispb/cpp/name_origin.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace lispb::cpp {
namespace {

static_assert(IntegerType{IntegerWidth::Bits8, false}.bit_width() == 8);
static_assert(IntegerType{IntegerWidth::Bits8, true}.bit_width() == 8);
static_assert(IntegerType{IntegerWidth::Bits16, false}.bit_width() == 16);
static_assert(IntegerType{IntegerWidth::Bits16, true}.bit_width() == 16);
static_assert(IntegerType{IntegerWidth::Bits32, false}.bit_width() == 32);
static_assert(IntegerType{IntegerWidth::Bits32, true}.bit_width() == 32);
static_assert(IntegerType{IntegerWidth::Bits64, false}.bit_width() == 64);
static_assert(IntegerType{IntegerWidth::Bits64, true}.bit_width() == 64);

struct CppIRTest : testing::Test {
    auto render(std::vector<NodeId> body) -> ErrorOr<std::string> {
        FunctionDefinition function;
        function.name = ir.name("example");
        function.return_type = types.standard_types().void_;
        function.implementation.body = std::move(body);

        CppRenderer renderer{ir, diagnostics};
        return renderer.render({.nodes = {ir.include_dependencies(), ir.add_function(function)}});
    }

    auto render_expressions(std::initializer_list<Expr> expressions) -> ErrorOr<std::string> {
        std::vector<NodeId> body;
        for (auto const expression : expressions) {
            body.push_back(ir.expr_stmt(expression));
        }

        return render(std::move(body));
    }

    Strings strings;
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
    test_support::expect_contains_all(*output,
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
        ir.binary(Assign, a, ir.binary(AddAssign, b, c)),
        ir.binary(Assign, assignment, c),
        ir.binary(SubtractAssign, a, b),
        ir.binary(MultiplyAssign, a, b),
        ir.binary(DivideAssign, a, b),
        ir.binary(ModuloAssign, a, b),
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
                                          "a = b += c;",
                                          "(a = b) = c;",
                                          "a -= b;",
                                          "a *= b;",
                                          "a /= b;",
                                          "a %= b;",
                                          "choose<(a > b)>(a > b);",
                                      });
}

TEST_F(CppIRTest, RendersPrefixAndPostfixOperators) {
    using enum UnaryOperator;
    auto const a{ir.named("a")};
    auto const ptr{ir.named("ptr")};
    auto const sum{ir.binary(BinaryOperator::Add, a, ir.named("b"))};

    auto const output{render_expressions({
        ir.unary(Plus, ir.unary(Plus, a)),
        ir.unary(Negate, ir.unary(Negate, a)),
        ir.unary(AddressOf, a),
        ir.unary(BitwiseComplement, sum),
        ir.unary(PrefixIncrement, a),
        ir.unary(PrefixDecrement, a),
        ir.unary(PostfixDecrement, a),
        ir.unary(Dereference, ir.unary(PostfixIncrement, ptr)),
        ir.unary(PostfixIncrement, ir.unary(Dereference, ptr)),
    })};
    ASSERT_TRUE(output);
    test_support::expect_contains_all(*output,
                                      {
                                          "+(+a);",
                                          "-(-a);",
                                          "&a;",
                                          "~(a + b);",
                                          "++a;",
                                          "--a;",
                                          "a--;",
                                          "*ptr++;",
                                          "(*ptr)++;",
                                      });
}

TEST_F(CppIRTest, RendersSizeAndAlignmentWithDependencies) {
    auto const packet{types.named("net::Packet", {"packet.h"})};
    auto const buffer{types.named("io::Buffer", {"buffer.h"})};
    auto const packet_header{strings.intern("packet.h")};
    EXPECT_EQ(packet, types.named("net::Packet", {packet_header}));
    EXPECT_EQ(types.named("net::Packet"), types.named("net::Packet", {}));
    EXPECT_EQ(types.intern("auto"), types.intern("auto", {}));

    std::string const long_header(4096, 'a');
    auto const extended{types.named(types.spelling(packet),
                                    {long_header, strings.view(packet_header), long_header})};
    EXPECT_EQ(types.spelling(extended), "net::Packet");
    auto const headers{types.dependencies(extended)};
    ASSERT_EQ(headers.size(), 3u);
    EXPECT_EQ(headers[0], strings.intern(long_header));
    EXPECT_EQ(headers[1], packet_header);
    EXPECT_EQ(headers[2], headers[0]);

    auto const pointer{ir.named("ptr", {strings.intern("pointer.h")})};
    auto const size{ir.size_of(packet)};
    auto const alignment{ir.align_of(buffer)};
    auto const operand_size{ir.size_of(
        ir.binary(BinaryOperator::Add, ir.unary(UnaryOperator::Dereference, pointer), alignment))};

    for (auto const query : {size, alignment, operand_size}) {
        EXPECT_EQ(ir.expression_type(query), types.standard_types().size_t);
    }

    auto const output{render_expressions({ir.binary(BinaryOperator::Add, size, operand_size)})};
    ASSERT_TRUE(output);
    test_support::expect_contains_all(
        *output,
        {
            "#include \"packet.h\"",
            "#include \"buffer.h\"",
            "#include \"pointer.h\"",
            "sizeof(net::Packet) + sizeof(*ptr + alignof(io::Buffer));",
        });
    EXPECT_FALSE(output->contains("#include <cstddef>"));
}

TEST_F(CppIRTest, RendersAliasTemplateWithParameterAndTargetDependencies) {
    auto const& standard{types.standard_types()};
    auto const parameters{ir.template_declaration({
        ir.type_template_parameter(strings.intern("T")),
        ir.value_template_parameter(standard.size_t, strings.intern("N")),
    })};
    auto const target{
        ir.template_type(standard.array, {ir.type_reference(types.named("T")), ir.named("N")})};
    auto const alias{ir.using_declaration("Buffer", target, parameters)};

    CppRenderer renderer{ir, diagnostics};
    auto const output{renderer.render({.nodes = {ir.include_dependencies(), alias}})};
    ASSERT_TRUE(output);
    test_support::expect_contains_all(
        *output,
        {
            "#include <array>",
            "#include <cstddef>",
            "template <typename T, std::size_t N>\nusing Buffer = std::array<T, N>;",
        });
}

TEST_F(CppIRTest, RendersAndTraversesIfElseBranches) {
    auto const item{types.named("data::Item", NameOrigin::global)};
    auto const local{ir.variable("int", "data")};
    auto const first{ir.variable(item, "value")};
    auto const second{ir.variable(item, "value")};
    auto const fallback{ir.expr_stmt(ir.call(ir.name("fallback", {"fallback.h"})))};
    auto const branch{ir.if_stmt(ir.named("ready"),
                                 ir.save_nodes({local, first}),
                                 false,
                                 ir.save_nodes({second, fallback}))};

    std::vector<NodeId> children;
    ir.for_each_child(branch, [&](NodeId child) { children.push_back(child); });
    EXPECT_EQ(children, (std::vector<NodeId>{local, first, second, fallback}));

    auto const body{ir.save_nodes({ir.return_stmt()})};
    auto const output{render({
        branch,
        ir.if_stmt(ir.named("done"), body),
        ir.if_stmt(ir.named("enabled"), body, true, ir.save_nodes({})),
    })};
    ASSERT_TRUE(output);
    test_support::expect_contains_all(
        *output,
        {
            "#include \"fallback.h\"",
            "if (ready) {\nint data{};\n::data::Item value{};\n} else {\ndata::Item "
            "value{};\nfallback();\n}",
            "if (done) {\nreturn;\n}\nif constexpr (enabled) {\nreturn;\n} else {\n\n}",
        });
}

}
}
