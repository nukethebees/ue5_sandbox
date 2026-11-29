#include "cpp_ir_test.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <codegen/ast/binary_operator.h>
#include <codegen/ast/cpp_files.h>
#include <codegen/ast/cpp_ir.h>
#include <codegen/ast/cpp_renderer.h>
#include <codegen/ast/cpp_types.h>
#include <codegen/ast/expr.h>
#include <codegen/ast/expr_kind.h>
#include <codegen/ast/function_body_layout.h>
#include <codegen/ast/function_definition.h>
#include <codegen/ast/function_receiver.h>
#include <codegen/ast/indices.h>
#include <codegen/ast/node_id.h>
#include <codegen/ast/node_list_builder.h>
#include <codegen/ast/return_syntax.h>
#include <codegen/ast/unary_operator.h>
#include <codegen/cpp_string.h>
#include <codegen/schema/declarations.h>
#include <lispb/compiler_storage.h>
#include <lispb/indices.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <cassert>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace lispb::codegen {
using lispb::test_support::expect_contains_all;

TEST_F(ExprTest, UsesIntegerDestinationsWithoutChangingStandaloneLiterals) {
    auto const value{ir.literal(std::uint64_t{255})};
    auto const original_type{ir.expression_type(value)};
    auto const qualified{types.decorate(types.std.u8, "", " const")};
    expect_rendered(ir.variable(qualified, ir.name("count"), value),
                    "std::uint8_t const count{255};");
    expect_rendered(ir.static_cast_expr(types.std.u8, value), "std::uint8_t{255}");
    expect_rendered(ir.static_cast_expr(types.std.u8, ir.literal(0)), "std::uint8_t{0}");
    expect_rendered(ir.static_cast_expr(types.intern("unsigned int"), ir.literal(0)),
                    "static_cast<unsigned int>(0)");
    expect_rendered(
        ir.static_cast_expr(types.decorate(types.std.i32, "", " const&"), ir.literal(0)),
        "static_cast<std::int32_t const&>(0)");
    expect_rendered(ir.static_cast_expr(types.named("T::value_type"), ir.literal(0)),
                    "static_cast<T::value_type>(0)");
    expect_rendered(ir.static_cast_expr(types.std.u8, ir.literal(std::uint64_t{256})),
                    "static_cast<std::uint8_t>(256ULL)");
    expect_rendered(value, "255ULL");
    EXPECT_EQ(ir.expression_type(value), original_type);
    expect_rendered(ir.variable(types.intern("auto"), ir.name("count"), value),
                    "auto count{255ULL};");
    expect_rendered(ir.variable(types.std.i8, ir.name("count"), ir.literal(std::int64_t{-128})),
                    "std::int8_t count{-128};");
    expect_rendered(ir.variable(types.std.i64,
                                ir.name("count"),
                                ir.literal(std::numeric_limits<std::int64_t>::min())),
                    "std::int64_t count{(-9223372036854775807 - 1)};");
    expect_rendered(ir.variable(types.std.u64,
                                ir.name("count"),
                                ir.literal(std::numeric_limits<std::uint64_t>::max())),
                    "std::uint64_t count{18446744073709551615ULL};");
}

TEST_F(ExprTest, PreservesConditionalConversionsAndArithmeticIntermediates) {
    auto const mixed{
        ir.conditional(ir.named("ready"), ir.literal(-1), ir.literal(std::uint32_t{1}))};
    expect_rendered(ir.variable(types.std.u64, ir.name("value"), mixed),
                    "std::uint64_t value{ready ? 4294967295 : 1};");
    auto const signed_wider{ir.conditional(
        ir.named("ready"), ir.literal(std::int64_t{-1}), ir.literal(std::uint32_t{1}))};
    expect_rendered(ir.variable(types.std.i8, ir.name("value"), signed_wider),
                    "std::int8_t value{ready ? -1 : 1};");
    auto const arithmetic{ir.binary(
        BinaryOperator::subtract, ir.literal(std::uint64_t{0}), ir.literal(std::uint64_t{1}))};
    expect_rendered(ir.variable(types.std.i64, ir.name("value"), arithmetic),
                    "std::int64_t value{0ULL - 1ULL};");
}

TEST_F(ExprTest, SharesIntegerEmissionAcrossWidthsAndConversions) {
    auto check =
        [&](auto number, std::string_view standalone, CppTypeId type, std::string_view converted) {
            auto const value{ir.literal(number)};
            expect_rendered(value, standalone);
            expect_rendered(ir.variable(types.std.i32, ir.name("value"), value),
                            "std::int32_t value{7};");
            expect_rendered(ir.static_cast_expr(type, value), converted);
        };
    check(std::int8_t{7}, "std::int8_t{7}", types.std.i8, "std::int8_t{7}");
    check(std::int16_t{7}, "std::int16_t{7}", types.std.i16, "std::int16_t{7}");
    check(std::int32_t{7}, "7", types.std.i32, "std::int32_t{7}");
    check(std::int64_t{7}, "7LL", types.std.i64, "std::int64_t{7}");
    check(std::uint8_t{7}, "std::uint8_t{7}", types.std.u8, "std::uint8_t{7}");
    check(std::uint16_t{7}, "std::uint16_t{7}", types.std.u16, "std::uint16_t{7}");
    check(std::uint32_t{7}, "7U", types.std.u32, "std::uint32_t{7}");
    check(std::uint64_t{7}, "7ULL", types.std.u64, "std::uint64_t{7}");

    expect_rendered(ir.static_cast_expr(types.std.u32, ir.literal(std::int8_t{-1})),
                    "static_cast<std::uint32_t>(std::int8_t{-1})");
    expect_rendered(
        ir.static_cast_expr(types.std.i32, ir.literal(std::numeric_limits<std::int64_t>::min())),
        "static_cast<std::int32_t>((-9223372036854775807LL - 1))");
}

TEST_F(ExprTest, UsesEnumUnderlyingTypeForStructuredInitializers) {
    auto const values{
        ir.enumeration(ir.store_text("Value"),
                       types.std.u8,
                       {ir.enumerator(ir.store_text("First"), ir.literal(std::uint64_t{7})),
                        ir.enumerator(ir.store_text("Second"), ir.authored_fragment("1 << 3"))})};
    expect_rendered(values,
                    "enum class Value : std::uint8_t {\n"
                    "    First = 7,\n"
                    "    Second = 1 << 3,\n"
                    "};");
    auto const dependency{types.dependency("external_value", "external.h")};
    auto const dependent{ir.enumeration(
        ir.store_text("Dependent"),
        types.std.int_,
        {ir.enumerator(ir.store_text("Value"),
                       ir.reference(ir.name("external_value", {dependency}), types.std.int_))})};
    EXPECT_EQ(collected_dependencies(ir, dependent), std::vector<TypeDependencyId>{dependency});
}

TEST_F(ExprTest, ResolvesAliasesDefaultsReturnsAndAssignments) {
    auto const alias{ir.using_declaration(ir.strings.intern("Count"), types.std.u8)};
    auto const count_type{types.named("Count")};
    auto const function{ir.add_function(
        {.name = ir.name("calculate"),
         .return_type = count_type,
         .parameters = {ir.parameter(count_type, "count", ir.literal(std::uint64_t{7}))},
         .implementation = {.kind = FunctionImplementationKind::body,
                            .body = {ir.assignment(ir.named("count"), ir.literal(std::uint64_t{8})),
                                     ir.return_stmt(ir.literal(std::uint64_t{9}))}},
         .flags = FunctionDefinition::header_definition})};
    auto const scope{
        ir.namespace_node(ir.strings.intern("example"), {alias, ir.header_function(function)})};
    auto const output{renderer.render(scope)};
    expect_contains_all(output, {"count = 7", "count = 8;", "return 9;"});
}

TEST_F(ExprTest, SimplifiesOnlyUnambiguousNonTemplateCalls) {
    auto function = [&](CppTypeId type) {
        return ir.add_function({.name = ir.name("consume"),
                                .return_type = types.std.void_,
                                .parameters = {ir.parameter(type, "value")}});
    };
    auto const first{function(types.std.u8)};
    auto const call{ir.expr_stmt(ir.call(ir.name("consume"), {ir.literal(std::uint64_t{7})}))};
    auto const scope_name{ir.strings.intern("example")};
    EXPECT_NE(renderer.render(ir.namespace_node(scope_name, {ir.declaration(first), call}))
                  .find("consume(7);"),
              std::string::npos);
    auto const second{function(types.std.u64)};
    EXPECT_NE(renderer
                  .render(ir.namespace_node(scope_name,
                                            {ir.declaration(first), ir.declaration(second), call}))
                  .find("consume(7ULL);"),
              std::string::npos);
}

TEST_F(ExprTest, UsesAggregateMemberTypesAndNestedArrayElements) {
    auto const record{ir.add_record(
        {.name = ir.name("Counts"),
         .children = {ir.instance_member(types.std.u8, ir.strings.intern("small")),
                      ir.instance_member(types.std.i16, ir.strings.intern("large"))}})};
    auto const value{
        ir.variable(types.named("Counts"),
                    ir.name("counts"),
                    ir.init_list({ir.literal(std::uint64_t{7}), ir.literal(std::int64_t{-8})}))};
    auto const scope{ir.namespace_node(ir.strings.intern("example"), {record, value})};
    EXPECT_NE(renderer.render(scope).find("Counts counts{7, -8};"), std::string::npos);
    auto const inner{types.template_type(types.std.array, {types.std.u8, types.intern("2")})};
    auto const outer{types.template_type(types.std.array, {inner, types.intern("1")})};
    expect_rendered(
        ir.init_list({ir.init_list({ir.literal(std::uint64_t{7}), ir.literal(std::uint64_t{8})})},
                     outer),
        "std::array<std::array<std::uint8_t, 2>, 1>{{7, 8}}");
    auto const nested{
        ir.add_record({.name = ir.name("Nested"),
                       .children = {ir.instance_member(inner, ir.strings.intern("values")),
                                    ir.instance_member(types.std.u8, ir.strings.intern("last"))}})};
    auto const nested_value{ir.variable(types.named("Nested"),
                                        ir.name("nested"),
                                        ir.init_list({ir.literal(std::uint64_t{1}),
                                                      ir.literal(std::uint64_t{2}),
                                                      ir.literal(std::uint64_t{3})}))};
    EXPECT_NE(
        renderer.render(ir.namespace_node(ir.strings.intern("example"), {nested, nested_value}))
            .find("Nested nested{1ULL, 2ULL, 3ULL};"),
        std::string::npos);
}

TEST_F(ExprTest, KeepsDeducedLambdaReturnsSeparateAndUsesConstructorMembers) {
    auto const lambda{ir.lambda({}, {}, ir.block({ir.return_stmt(ir.literal(std::uint64_t{7}))}))};
    auto const function{ir.add_function(
        {.name = ir.name("calculate"),
         .return_type = types.std.u8,
         .implementation = {.kind = FunctionImplementationKind::body,
                            .body = {ir.variable(types.intern("auto"), ir.name("helper"), lambda),
                                     ir.return_stmt(ir.literal(std::uint64_t{8}))}}})};
    auto const output{renderer.render(ir.definition(function))};
    expect_contains_all(output, {"return 7ULL;", "return 8;"});

    auto const constructor{ir.add_function(
        {.name = ir.name("Counter"),
         .kind = FunctionKind::constructor,
         .parameters = {ir.parameter(types.std.u64, "count")},
         .implementation = {.kind = FunctionImplementationKind::body,
                            .initializers = {ir.member_initializer(ir.strings.intern("count"),
                                                                   ir.literal(std::uint64_t{9}))}},
         .flags = FunctionDefinition::header_definition})};
    auto const record{ir.add_record(
        {.name = ir.name("Counter"),
         .children = {ir.header_function(constructor),
                      ir.instance_member(types.std.u8, ir.strings.intern("count"))}})};
    EXPECT_NE(renderer.render(record).find("count{9}"), std::string::npos);
}

TEST_F(ExprTest, KeepsTemplateAndAdlSensitiveCallsTyped) {
    auto const function{ir.add_function(
        {.name = ir.name("consume"),
         .return_type = types.std.void_,
         .parameters = {ir.parameter(types.named("T"), "value")},
         .template_declaration =
             ir.template_declaration({ir.type_template_parameter(ir.strings.intern("T"))})})};
    auto const call{ir.expr_stmt(ir.call(ir.name("consume"), {ir.literal(std::uint64_t{7})}))};
    auto const output{renderer.render(
        ir.namespace_node(ir.strings.intern("example"), {ir.declaration(function), call}))};
    EXPECT_NE(output.find("consume(7ULL);"), std::string::npos);
    auto const adl_function{
        ir.add_function({.name = ir.name("apply"),
                         .return_type = types.std.void_,
                         .parameters = {ir.parameter(types.named("Widget"), "widget"),
                                        ir.parameter(types.std.u8, "value")}})};
    auto const adl_call{ir.expr_stmt(ir.call(
        ir.name("apply"),
        {ir.reference(ir.name("widget"), types.named("Widget")), ir.literal(std::uint64_t{7})}))};
    EXPECT_NE(renderer
                  .render(ir.namespace_node(ir.strings.intern("example"),
                                            {ir.declaration(adl_function), adl_call}))
                  .find("apply(widget, 7ULL);"),
              std::string::npos);
}

TEST_F(ExprTest, ResolvesArrayAliasElementsInTheirDeclarationScope) {
    auto const element{types.named("Element")};
    auto const array{types.template_type(types.std.array, {element, types.intern("1")})};
    auto const declarations{
        ir.namespace_node(ir.strings.intern("a"),
                          {ir.using_declaration(ir.strings.intern("Element"), types.std.u16),
                           ir.using_declaration(ir.strings.intern("Values"), array)})};
    auto const use{
        ir.namespace_node(ir.strings.intern("b"),
                          {ir.using_declaration(ir.strings.intern("Element"), types.std.u8),
                           ir.variable(types.named("a::Values", NameOrigin::global),
                                       ir.name("values"),
                                       ir.init_list({ir.literal(std::uint64_t{256})}))})};
    auto const output{renderer.render_nodes(std::vector{declarations, use}, {}, 1)};
    EXPECT_NE(output.find("a::Values values{256};"), std::string::npos) << output;
}
namespace {

TEST_F(ExprTest, RequiresExplicitRawAndSupportsIndependentCopies) {
    static_assert(!std::is_convertible_v<std::string, Expr>);
    static_assert(!std::is_convertible_v<char const*, Expr>);
    auto original{ir.call(ir.name("lookup"), {ir.named("value")})};
    auto copy{original};
    original = ir.literal(false);

    expect_rendered(copy, "lookup(value)");
    expect_rendered(original, "false");
    EXPECT_EQ(copy.kind(), ExprKind::call);
}

TEST_F(ExprTest, RendersCallsCastsAndInitializerLists) {
    auto const lookup{
        ir.call(ir.name("get_name"),
                {ir.scope_member(ir.types.named("project::Mode", NameOrigin::global), "Ready")})};
    expect_rendered(ir.init_list({lookup}, types.intern("FString")),
                    "FString{get_name(project::Mode::Ready)}");
    expect_rendered(ir.init_list({ir.literal(1), ir.literal(2)}), "{1, 2}");
    expect_rendered(ir.init_list({}, types.intern("FString")), "FString{}");
    expect_rendered(ir.init_list({}), "{}");

    std::vector<Syntax> numbers{8, ir.literal(1'234'567'890)};
    numbers.push_back(ir.literal(-12345.5));
    numbers.push_back(ir.literal(types.std.u32, "0xFFu"));
    auto const numeric_array{
        types.template_type(types.std.array, {types.std.f64, types.intern("10")})};
    expect_rendered(ir.init_list(numbers, numeric_array),
                    "std::array<double, 10>{\n    1234567890, 1234567890, 1234567890, 1234567890, "
                    "1234567890, 1234567890, 1234567890, 1234567890,\n    -12345.5, 0xFFu\n}");

    auto const long_callee{std::string(101, 'x')};
    auto const margin{ir.init_list({ir.named("control_padding")}, types.intern("FMargin"))};
    expect_rendered(ir.call(ir.name(long_callee), {margin}),
                    long_callee + "(FMargin{control_padding})");

    auto const text{std::string(45, 'x')};
    auto const word{ir.scope_member(types.named("Mode"), text)};
    auto const mode_name{"Mode::" + text};
    expect_rendered(ir.init_list({word, word}),
                    "{\n    " + mode_name + ",\n    " + mode_name + ",\n}");
    expect_rendered(ir.init_list({word, ir.literal(1), word}),
                    "{\n    " + mode_name + ",\n    1,\n    " + mode_name + ",\n}");

    auto const item{ir.string_literal(text)};
    auto const quoted{"\"" + text + "\""};
    auto const pair{ir.init_list({item, item})};
    expect_rendered(pair, "{" + quoted + ", " + quoted + "}");
    auto const array_type{
        types.template_type(types.std.array, {types.std.string_view, types.intern("2")})};
    expect_rendered(ir.instance_member(array_type, ir.strings.intern("items"), pair),
                    "std::array<std::string_view, 2> items{\n    " + quoted + ",\n    " + quoted +
                        ",\n};");
    auto const array{ir.init_list({item, item}, types.std.array)};
    expect_rendered(ir.variable(types.intern("auto"), "items", array),
                    "auto items{\n    std::array{\n        " + quoted + ",\n        " + quoted +
                        ",\n    },\n};");

    expect_rendered(ir.static_cast_expr(types.intern("int32"),
                                        ir.scope_member(ir.types.named("Mode"), "COUNT")),
                    "static_cast<int32>(Mode::COUNT)");
    expect_rendered(ir.call(ir.call(ir.name("factory")), {ir.literal(42)}), "factory()(42)");
}

TEST_F(ExprTest, PreservesBinaryGroupingAndPostfixBinding) {
    auto const inner{ir.binary(BinaryOperator::equal, ir.named("a"), ir.named("b"))};
    expect_rendered(ir.binary(BinaryOperator::equal, inner, ir.named("c")), "a == b == c");
    expect_rendered(ir.binary(BinaryOperator::equal, ir.named("c"), inner), "c == (a == b)");
    expect_rendered(ir.call(inner), "(a == b)()");
    expect_rendered(ir.call(ir.name("f"), {inner}), "f(a == b)");
    expect_rendered(ir.static_cast_expr(types.std.bool_, inner), "static_cast<bool>(a == b)");
}

TEST_F(ExprTest, RendersUnaryPointerAccessAndLogicalPrecedence) {
    auto const pointer{ir.named("state")};
    auto const data{ir.pointer_member_access(pointer, "data")};
    auto const missing{ir.binary(BinaryOperator::logical_or,
                                 ir.unary(UnaryOperator::logical_not, pointer),
                                 ir.unary(UnaryOperator::logical_not, data))};
    expect_rendered(missing, "!state || !state->data");
    expect_rendered(ir.unary(UnaryOperator::logical_not, missing), "!(!state || !state->data)");
    expect_rendered(ir.call(ir.name("test"), {missing}), "test(!state || !state->data)");
    expect_rendered(ir.binary(BinaryOperator::equal, missing, ir.literal(false)),
                    "(!state || !state->data) == false");
    expect_rendered(ir.member_access(ir.unary(UnaryOperator::dereference, pointer), "data"),
                    "(*state).data");
    expect_rendered(
        ir.unary(UnaryOperator::address_of, ir.unary(UnaryOperator::address_of, pointer)),
        "&(&state)");
    expect_rendered(ir.binary(BinaryOperator::not_equal,
                              ir.named("this"),
                              ir.unary(UnaryOperator::address_of, ir.named("other"))),
                    "this != &other");
    expect_rendered(ir.binary(BinaryOperator::divide,
                              ir.named("a"),
                              ir.binary(BinaryOperator::multiply, ir.named("b"), ir.named("c"))),
                    "a / (b * c)");
    auto const expression{
        ir.unary(UnaryOperator::logical_not,
                 ir.pointer_member_access(ir.named("state", {types.dependency("state", "State.h")}),
                                          "data"))};
    auto const deps{collected_dependencies(ir, expression)};
    ASSERT_EQ(deps.size(), 1);
    EXPECT_EQ(types.dependency_header(deps.front()), "State.h");
}

TEST_F(ExprTest, PreservesBitwiseAndShiftPrecedence) {
    auto const value{ir.named("value")};
    auto const bit{ir.call(ir.name("bit"), {ir.named("field")})};
    auto const masked{ir.binary(BinaryOperator::bitwise_and, value, bit)};
    expect_rendered(ir.binary(BinaryOperator::not_equal, masked, ir.literal(0)),
                    "(value & bit(field)) != 0");
    expect_rendered(
        ir.binary(BinaryOperator::bitwise_and, value, ir.unary(UnaryOperator::bitwise_not, bit)),
        "value & ~bit(field)");
    auto const combined{ir.binary(BinaryOperator::bitwise_or, value, bit)};
    expect_rendered(ir.binary(BinaryOperator::shift_left,
                              combined,
                              ir.binary(BinaryOperator::add, ir.named("index"), ir.literal(1))),
                    "(value | bit(field)) << index + 1");
    expect_rendered(ir.unary(UnaryOperator::bitwise_not, combined), "~(value | bit(field))");
    expect_rendered(ir.member_call(combined, "test"), "(value | bit(field)).test()");
}

TEST_F(AstTest, RendersRefQualifiedMethodsAndInlineOutOfLineConstructors) {
    FunctionDefinition const spec{
        .name = ir.name(ir.strings.intern("view")),
        .return_type = types.intern("View"),
        .return_syntax = ReturnSyntax::trailing,
        .exception_specification = {.kind = FunctionExceptionKind::noexcept_},
        .receiver = FunctionReceiver::const_lvalue};
    expect_rendered(ir.declaration(ir.add_function(spec)), "auto view() const & noexcept -> View;");
    FunctionDefinition const rvalue_spec{
        .name = spec.name,
        .return_type = spec.return_type,
        .return_syntax = spec.return_syntax,
        .implementation = {.kind = FunctionImplementationKind::deleted},
        .exception_specification = spec.exception_specification,
        .receiver = FunctionReceiver::const_rvalue};
    expect_rendered(ir.definition(ir.add_function(rvalue_spec)),
                    "auto view() const && noexcept -> View = delete;");
    FunctionDefinition const constructor_spec{
        .name = ir.name(ir.strings.intern("View")),
        .kind = FunctionKind::constructor,
        .implementation = {.kind = FunctionImplementationKind::body, .body = {}},
        .flags = FunctionDefinition::inline_header_definition,
        .formatting = {.body_layout = FunctionBodyLayout::compact}};
    auto const constructor{
        ir.definition(ir.add_function(constructor_spec), ir.types.intern("View"), {}, true)};
    expect_rendered(constructor, "inline View::View() {  }");
}

TEST_F(ExprTest, RendersSizeofAndPreservesArithmeticGrouping) {
    auto const a{ir.named("a")};
    auto const b{ir.named("b")};
    auto const c{ir.named("c")};
    auto const sum{ir.binary(BinaryOperator::add, a, b)};
    auto const product{ir.binary(BinaryOperator::multiply, b, c)};
    expect_rendered(ir.binary(BinaryOperator::multiply, sum, c), "(a + b) * c");
    expect_rendered(ir.binary(BinaryOperator::add, a, product), "a + b * c");
    expect_rendered(ir.binary(BinaryOperator::multiply, a, product), "a * (b * c)");
    expect_rendered(ir.binary(BinaryOperator::add, a, ir.binary(BinaryOperator::subtract, b, c)),
                    "a + (b - c)");
    expect_rendered(ir.binary(BinaryOperator::multiply,
                              ir.named("count"),
                              ir.sizeof_type(types.intern("Element"))),
                    "count * sizeof(Element)");
    expect_rendered(ir.static_cast_expr(types.std.int_, ir.sizeof_type(types.intern("Element"))),
                    "static_cast<int>(sizeof(Element))");
}

TEST_F(ExprTest, CollectsSizeofTypeDependenciesThroughArithmetic) {
    auto const element{types.intern("Element", {types.dependency("Element", "Project/Element.h")})};
    FunctionDefinition const function{
        .name = ir.name(ir.strings.intern("bytes")),
        .return_type = types.intern("auto"),
        .implementation = {
            .kind = FunctionImplementationKind::body,
            .body = {ir.return_stmt(
                ir.binary(BinaryOperator::multiply, ir.literal(2), ir.sizeof_type(element)))}}};
    auto const file{ir.files.add(
        {.path = ir.strings.intern("Example.h"),
         .nodes = {ir.include_dependencies(), ir.definition(ir.add_function(function))}})};
    auto const output{CppRenderer{ir}.render(file)};
    expect_contains_all(output, {"#include \"Project/Element.h\"", "return 2 * sizeof(Element);"});
}

TEST_F(ExprTest, KeepsRawVerbatimAndProtectsNestedRawOperands) {
    Expr const raw_expr{ir.raw_expr(types.std.int_, "left, right")};
    expect_rendered(raw_expr, "left, right");
    expect_rendered(ir.return_stmt(raw_expr), "return left, right;");
    expect_rendered(ir.call(ir.name("f"), {raw_expr}), "f((left, right))");
    expect_rendered(ir.call(ir.raw_expr(types.std.int_, "*function_pointer")),
                    "(*function_pointer)()");
    expect_rendered(ir.binary(BinaryOperator::equal, raw_expr, ir.literal(0)),
                    "(left, right) == 0");
    expect_rendered(ir.binary(BinaryOperator::equal, ir.literal(0), raw_expr),
                    "0 == (left, right)");
    expect_rendered(ir.static_cast_expr(types.std.int_, raw_expr),
                    "static_cast<int>((left, right))");
    expect_rendered(ir.init_list({raw_expr}), "{(left, right)}");
}

TEST_F(ExprTest, RendersMemberAccessAndSubscriptsWithPostfixBinding) {
    auto const other_values{ir.member_access(ir.named("other"), "values")};
    auto const element{ir.subscript(other_values, ir.named("index"))};
    expect_rendered(element, "other.values[index]");
    expect_rendered(ir.member_call(element, "size"), "other.values[index].size()");
    expect_rendered(ir.subscript(ir.call(ir.name("get_values")), ir.named("index")),
                    "get_values()[index]");
    expect_rendered(ir.member_call(ir.named("values"), "set", {ir.named("index"), ir.literal(42)}),
                    "values.set(index, 42)");
    auto const difference{ir.binary(BinaryOperator::subtract, ir.named("end"), ir.named("count"))};
    expect_rendered(ir.subscript(other_values, difference), "other.values[end - count]");
    expect_rendered(ir.subscript(difference, ir.named("index")), "(end - count)[index]");
    expect_rendered(ir.member_access(difference, "value"), "(end - count).value");
    expect_rendered(ir.member_access(ir.raw_expr(types.std.int_, "*pointer"), "value"),
                    "(*pointer).value");
    expect_rendered(ir.subscript(ir.raw_expr(types.std.int_, "*pointer"),
                                 ir.raw_expr(types.std.int_, "first, last")),
                    "(*pointer)[(first, last)]");
}

TEST_F(ExprTest, PreservesSubtractionAndComparisonPrecedence) {
    auto const a{ir.named("a")};
    auto const b{ir.named("b")};
    auto const c{ir.named("c")};
    auto const subtraction{ir.binary(BinaryOperator::subtract, a, b)};
    auto const comparison{ir.binary(BinaryOperator::greater_equal, a, b)};
    auto const equality{ir.binary(BinaryOperator::equal, a, b)};

    expect_rendered(ir.binary(BinaryOperator::subtract, subtraction, c), "a - b - c");
    expect_rendered(ir.binary(BinaryOperator::subtract, c, subtraction), "c - (a - b)");
    expect_rendered(ir.binary(BinaryOperator::greater_equal, subtraction, c), "a - b >= c");
    expect_rendered(ir.binary(BinaryOperator::subtract, comparison, c), "(a >= b) - c");
    expect_rendered(ir.binary(BinaryOperator::subtract, c, comparison), "c - (a >= b)");
    expect_rendered(ir.binary(BinaryOperator::equal, comparison, c), "a >= b == c");
    expect_rendered(ir.binary(BinaryOperator::greater_equal, equality, c), "(a == b) >= c");
    expect_rendered(ir.binary(BinaryOperator::greater_equal, c, comparison), "c >= (a >= b)");
    expect_rendered(ir.binary(BinaryOperator::greater, subtraction, c), "a - b > c");
    expect_rendered(ir.binary(BinaryOperator::greater, equality, c), "(a == b) > c");
    expect_rendered(ir.binary(BinaryOperator::greater, a, ir.binary(BinaryOperator::greater, b, c)),
                    "a > (b > c)");
    expect_rendered(ir.binary(BinaryOperator::subtract, c, ir.raw_expr(types.std.int_, "a - b")),
                    "c - (a - b)");
}

TEST_F(ExprTest, CollectsMemberObjectAndSubscriptIndexDependencies) {
    auto const object{types.dependency("get_rows", "Project/Rows.h")};
    auto const index{types.dependency("get_index", "Project/Index.h")};
    auto const expression{
        ir.subscript(ir.member_access(ir.call(ir.name("get_rows", {object})), "values"),
                     ir.call(ir.name("get_index", {index})))};
    EXPECT_EQ(collected_dependencies(ir, expression),
              (std::vector<TypeDependencyId>{object, index}));
    EXPECT_EQ(collected_dependencies(ir, ir.assignment(expression, ir.literal(42))),
              (std::vector<TypeDependencyId>{object, index}));
}

TEST_F(ExprTest, RendersStringLiteralsWithoutChangingContents) {
    expect_rendered(ir.string_literal(""), "\"\"");
    expect_rendered(ir.string_literal("a\"b\\c\n\r\t"), R"("a\"b\\c\n\r\t")");
    expect_rendered(ir.string_literal(std::string_view{"\0"
                                                       "7\001"
                                                       "f\177",
                                                       5}),
                    R"("\0007\001f\177")");
    expect_rendered(ir.string_literal("caf\xc3\xa9"), "\"caf\xc3\xa9\"");
    expect_rendered(ir.raw_string_literal(""), "R\"cpp()cpp\"");
    expect_rendered(ir.raw_string_literal("(define name \"a\\b\")\n"),
                    "R\"cpp((define name \"a\\b\")\n)cpp\"");
    expect_rendered(ir.raw_string_literal(")cpp\" )cpp0\""),
                    R"expected(R"cpp1()cpp" )cpp0")cpp1")expected");
    EXPECT_EQ(escape_cpp_string(std::string_view{"\0"
                                                 "7\001"
                                                 "f\177",
                                                 5}),
              "\\0007\\001f\\177");
}

TEST_F(ExprTest, CollectsDependenciesFromEveryOperandAndType) {
    auto const callee{types.dependency("make", "Project/Make.h")};
    auto const left{types.dependency("left", "Project/Left.h")};
    auto const right{types.dependency("right", "Project/Right.h")};
    auto const cast_type{types.dependency("Count", "Project/Count.h")};
    auto const list_type{types.dependency("Value", "Project/Value.h")};
    auto const raw_dependency{types.dependency("macro", "Project/Macro.h")};
    auto const expression{ir.init_list(
        {ir.call(
            ir.name("make", {callee}),
            {ir.binary(BinaryOperator::equal, ir.named("left", {left}), ir.named("right", {right})),
             ir.static_cast_expr(types.intern("Count", {cast_type}),
                                 ir.raw_expr(types.std.int_, "MACRO", {raw_dependency}))})},
        types.intern("Value", {list_type}))};

    EXPECT_EQ(
        collected_dependencies(ir, expression),
        (std::vector<TypeDependencyId>{list_type, callee, left, right, cast_type, raw_dependency}));
}

TEST_F(ExprTest, StmtsCollectInitializersAndAssignmentOperands) {
    auto const make{types.dependency("make", "Project/Make.h")};
    auto const target{types.dependency("target", "Project/Target.h")};
    auto const expression{ir.call(ir.name("make", {make}))};
    EXPECT_EQ(collected_dependencies(ir, ir.expr_stmt(expression)),
              std::vector<TypeDependencyId>{make});
    EXPECT_EQ(collected_dependencies(ir, ir.return_stmt(expression)),
              std::vector<TypeDependencyId>{make});
    EXPECT_EQ(
        collected_dependencies(
            ir, ir.instance_member(types.intern("auto"), ir.strings.intern("value"), expression)),
        std::vector<TypeDependencyId>{make});
    EXPECT_EQ(collected_dependencies(
                  ir, ir.variable(types.intern("auto"), ir.strings.intern("value"), expression)),
              std::vector<TypeDependencyId>{make});
    EXPECT_EQ(collected_dependencies(ir, ir.assignment(ir.named("target", {target}), expression)),
              (std::vector<TypeDependencyId>{target, make}));
}

TEST_F(ExprTest, PreservesAbsentEmptyAndStructuredInitializers) {
    expect_rendered(ir.instance_member(types.std.int_, ir.strings.intern("value")), "int value;");
    expect_rendered(
        ir.instance_member(types.std.int_, ir.strings.intern("value"), ir.init_list({})),
        "int value{};");
    expect_rendered(ir.instance_member(types.std.int_, ir.strings.intern("value"), ir.literal(42)),
                    "int value{42};");
    expect_rendered(ir.variable(types.std.int_, ir.strings.intern("value"), ir.init_list({})),
                    "int value{};");
    expect_rendered(
        ir.variable(types.intern("auto const"), ir.strings.intern("value"), ir.call(ir.name("f"))),
        "auto const value{f()};");
    expect_rendered(ir.return_stmt(), "return;");
}

TEST_F(AstTest, RendersNestedControlFlowWithExplicitBreaksAndSpacing) {
    NodeListBuilder body{ir};
    body.add(ir.if_stmt(ir.named("ready"),
                        ir.block({ir.return_stmt(ir.literal(true))}),
                        ir.block({ir.expr_stmt(ir.call(ir.name("retry")))})),
             2)
        .add(ir.break_stmt());
    NodeId const statement{ir.switch_stmt(
        ir.named("mode"),
        {ir.switch_case(ir.scope_member(ir.types.named("Mode"), "Ready"), ir.block(body.build())),
         ir.switch_case(std::nullopt, ir.block({ir.return_stmt(ir.literal(false))}))})};

    EXPECT_EQ(CppRenderer{ir}.render(statement, {.indent_level = 1}),
              "    switch (mode) {\n"
              "    case Mode::Ready: {\n"
              "        if (ready) {\n"
              "            return true;\n"
              "        } else {\n"
              "            retry();\n"
              "        }\n"
              "\n"
              "        break;\n"
              "    }\n"
              "    default: {\n"
              "        return false;\n"
              "    }\n"
              "    }");
}

TEST_F(AstTest, RendersEmptyControlFlowAndStandaloneBlocks) {
    expect_rendered(ir.block({}), "{\n\n}");
    expect_rendered(ir.block({ir.return_stmt()}), "{\n    return;\n}");
    expect_rendered(ir.if_stmt(ir.named("ready"), ir.block({})), "if (ready) {\n\n}");
    expect_rendered(ir.switch_stmt(ir.named("mode"), {}), "switch (mode) {\n}");
    expect_rendered(ir.switch_stmt(ir.named("mode"), {ir.switch_case(std::nullopt, ir.block({}))}),
                    "switch (mode) {\ndefault: {\n\n}\n}");
}

TEST_F(AstTest, VisitsBothBranchesAndAllSwitchBodiesInOrder) {
    NodeId const branches{
        ir.if_stmt(ir.named("ready"), ir.block({ir.raw("then")}), ir.block({ir.raw("else")}))};
    NodeId const cases{
        ir.switch_stmt(ir.named("mode"),
                       {ir.switch_case(ir.literal(1), ir.block({ir.raw("one")})),
                        ir.switch_case(ir.literal(2), ir.block({ir.raw("two")})),
                        ir.switch_case(std::nullopt, ir.block({ir.raw("default")}))})};
    std::vector<std::string> visited;
    auto visit = [&](NodeId const& node) { visited.push_back(CppRenderer{ir}.render(node)); };
    ir.for_each_child(branches, visit);
    ir.for_each_child(cases, visit);
    EXPECT_EQ(visited, (std::vector<std::string>{"then", "else", "one", "two", "default"}));
}

TEST_F(AstTest, RendersUnbracedSwitchReturnsWithoutChangingOtherCases) {
    auto const selection{
        ir.switch_stmt(ir.named("field"),
                       {ir.switch_case(ir.scope_member(ir.types.named("Field"), "value"),
                                       ir.block({ir.return_stmt(ir.named("value"))}),
                                       false),
                        ir.switch_case(std::nullopt, ir.block({ir.return_stmt(ir.literal(0))}))})};
    EXPECT_EQ(
        CppRenderer{ir}.render(selection),
        "switch (field) {\ncase Field::value:\n    return value;\ndefault: {\n    return 0;\n}\n}");
}

TEST_F(AstTest, CollectsDeepControlFlowDependenciesOnlyForDefinitions) {
    auto symbol = [&](std::string const& name) {
        auto const header{"Project/" + name + ".h"};
        return ir.named(name, {types.dependency(name, header)});
    };
    auto const body_call{ir.call(symbol("body_only"), {symbol("argument_only")})};
    auto const selection{ir.switch_stmt(
        symbol("switch_only"),
        {ir.switch_case(symbol("case_only"), ir.block({ir.expr_stmt(body_call)})),
         ir.switch_case(std::nullopt,
                        ir.block({ir.block({ir.expr_stmt(ir.call(symbol("default_only")))})}))})};
    FunctionDefinition const spec{
        .name = ir.name(ir.strings.intern("f")),
        .return_type = types.std.void_,
        .implementation = {
            .kind = FunctionImplementationKind::body,
            .body = {ir.if_stmt(ir.call(symbol("condition_only")),
                                ir.block({selection}),
                                ir.block({ir.return_stmt(ir.call(symbol("else_only")))}))}}};
    auto const published_spec{ir.add_function(spec)};
    auto const file{
        ir.files.add({.path = ir.strings.intern("Example.h"),
                      .nodes = {ir.include_dependencies(), ir.declaration(published_spec)}})};
    EXPECT_EQ(renderer.render(file).find("Project/"), std::string::npos);

    ir.files.set_nodes(file, {ir.files.nodes(file).front(), ir.definition(published_spec)});
    auto const output{renderer.render(file)};
    for (auto const* name : {"condition_only",
                             "switch_only",
                             "case_only",
                             "body_only",
                             "argument_only",
                             "default_only",
                             "else_only"}) {
        auto const include{"#include \"Project/" + std::string{name} + ".h\""};
        EXPECT_NE(output.find(include), std::string::npos) << name;
        EXPECT_EQ(output.find(include), output.rfind(include)) << name;
    }
}

TEST_F(AstTest, DeduplicatesSharedSymbolDependenciesAndTheirNestedHeaders) {
    auto const symbol{types.dependency("make", "Project/Make.h")};
    auto const value{types.dependency("Value", "Project/Value.h")};
    auto const expression{ir.call(ir.name("make", {symbol, value}))};
    FunctionDefinition const function{.name = ir.name(ir.strings.intern("f")),
                                      .return_type = types.intern("auto"),
                                      .implementation = {.kind = FunctionImplementationKind::body,
                                                         .body = {ir.return_stmt(expression)}}};
    auto const file{ir.files.add(
        {.path = ir.strings.intern("Example.h"),
         .nodes = {ir.include_dependencies(),
                   ir.instance_member(types.intern("auto"), ir.strings.intern("value"), expression),
                   ir.definition(ir.add_function(function))}})};
    auto const output{CppRenderer{ir}.render(file)};
    for (auto const* header : {"Project/Make.h", "Project/Value.h"}) {
        EXPECT_NE(output.find(header), std::string::npos);
        EXPECT_EQ(output.find(header), output.rfind(header));
    }
}

} // namespace
} // namespace lispb::codegen
