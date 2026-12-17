#include "cpp_ir_test.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_files.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/expr_kind.h>
#include <lispb/cpp/function_body_layout.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/return_syntax.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/cpp_string.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declarations.h>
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

namespace lispb::cpp {
using lispb::test_support::expect_contains_all;

TEST_F(ExprTest, UsesIntegerDestinationsWithoutChangingStandaloneLiterals) {
    auto const value{ir_.literal(std::uint64_t{255})};
    auto const original_type{ir_.expression_type(value)};
    auto const qualified{types_.decorate(types_.std.u8, "", " const")};
    expect_rendered(ir_.variable(qualified, ir_.name("count"), value),
                    "std::uint8_t const count{255};");
    expect_rendered(ir_.static_cast_expr(types_.std.u8, value), "std::uint8_t{255}");
    expect_rendered(ir_.static_cast_expr(types_.std.u8, ir_.literal(0)), "std::uint8_t{0}");
    expect_rendered(ir_.static_cast_expr(types_.intern("unsigned int"), ir_.literal(0)),
                    "static_cast<unsigned int>(0)");
    expect_rendered(
        ir_.static_cast_expr(types_.decorate(types_.std.i32, "", " const&"), ir_.literal(0)),
        "static_cast<std::int32_t const&>(0)");
    expect_rendered(ir_.static_cast_expr(types_.named("T::value_type"), ir_.literal(0)),
                    "static_cast<T::value_type>(0)");
    expect_rendered(ir_.static_cast_expr(types_.std.u8, ir_.literal(std::uint64_t{256})),
                    "static_cast<std::uint8_t>(256ULL)");
    expect_rendered(value, "255ULL");
    EXPECT_EQ(ir_.expression_type(value), original_type);
    expect_rendered(ir_.variable(types_.intern("auto"), ir_.name("count"), value),
                    "auto count{255ULL};");
    expect_rendered(ir_.variable(types_.std.i8, ir_.name("count"), ir_.literal(std::int64_t{-128})),
                    "std::int8_t count{-128};");
    expect_rendered(ir_.variable(types_.std.i64,
                                 ir_.name("count"),
                                 ir_.literal(std::numeric_limits<std::int64_t>::min())),
                    "std::int64_t count{(-9223372036854775807 - 1)};");
    expect_rendered(ir_.variable(types_.std.u64,
                                 ir_.name("count"),
                                 ir_.literal(std::numeric_limits<std::uint64_t>::max())),
                    "std::uint64_t count{18446744073709551615ULL};");
}

TEST_F(ExprTest, PreservesConditionalConversionsAndArithmeticIntermediates) {
    auto const mixed{
        ir_.conditional(ir_.named("ready"), ir_.literal(-1), ir_.literal(std::uint32_t{1}))};
    expect_rendered(ir_.variable(types_.std.u64, ir_.name("value"), mixed),
                    "std::uint64_t value{ready ? 4294967295 : 1};");
    auto const signed_wider{ir_.conditional(
        ir_.named("ready"), ir_.literal(std::int64_t{-1}), ir_.literal(std::uint32_t{1}))};
    expect_rendered(ir_.variable(types_.std.i8, ir_.name("value"), signed_wider),
                    "std::int8_t value{ready ? -1 : 1};");
    auto const arithmetic{ir_.binary(
        BinaryOperator::subtract, ir_.literal(std::uint64_t{0}), ir_.literal(std::uint64_t{1}))};
    expect_rendered(ir_.variable(types_.std.i64, ir_.name("value"), arithmetic),
                    "std::int64_t value{0ULL - 1ULL};");
}

TEST_F(ExprTest, SharesIntegerEmissionAcrossWidthsAndConversions) {
    auto check =
        [&](auto number, std::string_view standalone, CppTypeId type, std::string_view converted) {
            auto const value{ir_.literal(number)};
            expect_rendered(value, standalone);
            expect_rendered(ir_.variable(types_.std.i32, ir_.name("value"), value),
                            "std::int32_t value{7};");
            expect_rendered(ir_.static_cast_expr(type, value), converted);
        };
    check(std::int8_t{7}, "std::int8_t{7}", types_.std.i8, "std::int8_t{7}");
    check(std::int16_t{7}, "std::int16_t{7}", types_.std.i16, "std::int16_t{7}");
    check(std::int32_t{7}, "7", types_.std.i32, "std::int32_t{7}");
    check(std::int64_t{7}, "7LL", types_.std.i64, "std::int64_t{7}");
    check(std::uint8_t{7}, "std::uint8_t{7}", types_.std.u8, "std::uint8_t{7}");
    check(std::uint16_t{7}, "std::uint16_t{7}", types_.std.u16, "std::uint16_t{7}");
    check(std::uint32_t{7}, "7U", types_.std.u32, "std::uint32_t{7}");
    check(std::uint64_t{7}, "7ULL", types_.std.u64, "std::uint64_t{7}");

    expect_rendered(ir_.static_cast_expr(types_.std.u32, ir_.literal(std::int8_t{-1})),
                    "static_cast<std::uint32_t>(std::int8_t{-1})");
    expect_rendered(
        ir_.static_cast_expr(types_.std.i32, ir_.literal(std::numeric_limits<std::int64_t>::min())),
        "static_cast<std::int32_t>((-9223372036854775807LL - 1))");
}

TEST_F(ExprTest, UsesEnumUnderlyingTypeForStructuredInitializers) {
    auto const values{ir_.enumeration(
        ir_.store_text("Value"),
        types_.std.u8,
        {ir_.enumerator(ir_.store_text("First"), ir_.literal(std::uint64_t{7})),
         ir_.enumerator(ir_.store_text("Second"), ir_.authored_fragment("1 << 3"))})};
    expect_rendered(values,
                    "enum class Value : std::uint8_t {\n"
                    "    First = 7,\n"
                    "    Second = 1 << 3,\n"
                    "};");
    auto const dependency{types_.dependency("external_value", "external.h")};
    auto const dependent{
        ir_.enumeration(ir_.store_text("Dependent"),
                        types_.std.int_,
                        {ir_.enumerator(ir_.store_text("Value"),
                                        ir_.reference(ir_.name("external_value", {dependency}),
                                                      types_.std.int_))})};
    EXPECT_EQ(collected_dependencies(ir_, dependent), std::vector<TypeDependencyId>{dependency});
}

TEST_F(ExprTest, ResolvesAliasesDefaultsReturnsAndAssignments) {
    auto const alias{ir_.using_declaration(ir_.strings.intern("Count"), types_.std.u8)};
    auto const count_type{types_.named("Count")};
    auto const function{ir_.add_function(
        {.name = ir_.name("calculate"),
         .return_type = count_type,
         .parameters = {ir_.parameter(count_type, "count", ir_.literal(std::uint64_t{7}))},
         .implementation = {.kind = FunctionImplementationKind::body,
                            .body = {ir_.assignment(ir_.named("count"),
                                                    ir_.literal(std::uint64_t{8})),
                                     ir_.return_stmt(ir_.literal(std::uint64_t{9}))}},
         .flags = FunctionDefinition::header_definition})};
    auto const scope{
        ir_.namespace_node(ir_.strings.intern("example"), {alias, ir_.header_function(function)})};
    auto const output{renderer_.render(diagnostics_, scope).value()};
    expect_contains_all(output, {"count = 7", "count = 8;", "return 9;"});
}

TEST_F(ExprTest, SimplifiesOnlyUnambiguousNonTemplateCalls) {
    auto function = [&](CppTypeId type) {
        return ir_.add_function({.name = ir_.name("consume"),
                                 .return_type = types_.std.void_,
                                 .parameters = {ir_.parameter(type, "value")}});
    };
    auto const first{function(types_.std.u8)};
    auto const call{ir_.expr_stmt(ir_.call(ir_.name("consume"), {ir_.literal(std::uint64_t{7})}))};
    auto const scope_name{ir_.strings.intern("example")};
    EXPECT_NE(
        renderer_
            .render(diagnostics_, ir_.namespace_node(scope_name, {ir_.declaration(first), call}))
            .value()
            .find("consume(7);"),
        std::string::npos);
    auto const second{function(types_.std.u64)};
    EXPECT_NE(renderer_
                  .render(diagnostics_,
                          ir_.namespace_node(
                              scope_name, {ir_.declaration(first), ir_.declaration(second), call}))
                  .value()
                  .find("consume(7ULL);"),
              std::string::npos);
}

TEST_F(ExprTest, UsesAggregateMemberTypesAndNestedArrayElements) {
    auto const record{ir_.add_record(
        {.name = ir_.name("Counts"),
         .children = {ir_.instance_member(types_.std.u8, ir_.strings.intern("small")),
                      ir_.instance_member(types_.std.i16, ir_.strings.intern("large"))}})};
    auto const value{ir_.variable(
        types_.named("Counts"),
        ir_.name("counts"),
        ir_.init_list({ir_.literal(std::uint64_t{7}), ir_.literal(std::int64_t{-8})}))};
    auto const scope{ir_.namespace_node(ir_.strings.intern("example"), {record, value})};
    EXPECT_NE(renderer_.render(diagnostics_, scope).value().find("Counts counts{7, -8};"),
              std::string::npos);
    auto const inner{types_.template_type(types_.std.array, {types_.std.u8, types_.intern("2")})};
    auto const outer{types_.template_type(types_.std.array, {inner, types_.intern("1")})};
    expect_rendered(
        ir_.init_list(
            {ir_.init_list({ir_.literal(std::uint64_t{7}), ir_.literal(std::uint64_t{8})})}, outer),
        "std::array<std::array<std::uint8_t, 2>, 1>{{7, 8}}");
    auto const nested{ir_.add_record(
        {.name = ir_.name("Nested"),
         .children = {ir_.instance_member(inner, ir_.strings.intern("values")),
                      ir_.instance_member(types_.std.u8, ir_.strings.intern("last"))}})};
    auto const nested_value{ir_.variable(types_.named("Nested"),
                                         ir_.name("nested"),
                                         ir_.init_list({ir_.literal(std::uint64_t{1}),
                                                        ir_.literal(std::uint64_t{2}),
                                                        ir_.literal(std::uint64_t{3})}))};
    EXPECT_NE(renderer_
                  .render(diagnostics_,
                          ir_.namespace_node(ir_.strings.intern("example"), {nested, nested_value}))
                  .value()
                  .find("Nested nested{1ULL, 2ULL, 3ULL};"),
              std::string::npos);
}

TEST_F(ExprTest, KeepsDeducedLambdaReturnsSeparateAndUsesConstructorMembers) {
    auto const lambda{
        ir_.lambda({}, {}, ir_.block({ir_.return_stmt(ir_.literal(std::uint64_t{7}))}))};
    auto const function{ir_.add_function(
        {.name = ir_.name("calculate"),
         .return_type = types_.std.u8,
         .implementation = {
             .kind = FunctionImplementationKind::body,
             .body = {ir_.variable(types_.intern("auto"), ir_.name("helper"), lambda),
                      ir_.return_stmt(ir_.literal(std::uint64_t{8}))}}})};
    auto const output{renderer_.render(diagnostics_, ir_.definition(function)).value()};
    expect_contains_all(output, {"return 7ULL;", "return 8;"});

    auto const constructor{ir_.add_function(
        {.name = ir_.name("Counter"),
         .kind = FunctionKind::constructor,
         .parameters = {ir_.parameter(types_.std.u64, "count")},
         .implementation = {.kind = FunctionImplementationKind::body,
                            .initializers = {ir_.member_initializer(
                                ir_.strings.intern("count"), ir_.literal(std::uint64_t{9}))}},
         .flags = FunctionDefinition::header_definition})};
    auto const record{ir_.add_record(
        {.name = ir_.name("Counter"),
         .children = {ir_.header_function(constructor),
                      ir_.instance_member(types_.std.u8, ir_.strings.intern("count"))}})};
    EXPECT_NE(renderer_.render(diagnostics_, record).value().find("count{9}"), std::string::npos);
}

TEST_F(ExprTest, KeepsTemplateAndAdlSensitiveCallsTyped) {
    auto const function{ir_.add_function(
        {.name = ir_.name("consume"),
         .return_type = types_.std.void_,
         .parameters = {ir_.parameter(types_.named("T"), "value")},
         .template_declaration =
             ir_.template_declaration({ir_.type_template_parameter(ir_.strings.intern("T"))})})};
    auto const call{ir_.expr_stmt(ir_.call(ir_.name("consume"), {ir_.literal(std::uint64_t{7})}))};
    auto const output{renderer_
                          .render(diagnostics_,
                                  ir_.namespace_node(ir_.strings.intern("example"),
                                                     {ir_.declaration(function), call}))
                          .value()};
    EXPECT_NE(output.find("consume(7ULL);"), std::string::npos);
    auto const adl_function{
        ir_.add_function({.name = ir_.name("apply"),
                          .return_type = types_.std.void_,
                          .parameters = {ir_.parameter(types_.named("Widget"), "widget"),
                                         ir_.parameter(types_.std.u8, "value")}})};
    auto const adl_call{
        ir_.expr_stmt(ir_.call(ir_.name("apply"),
                               {ir_.reference(ir_.name("widget"), types_.named("Widget")),
                                ir_.literal(std::uint64_t{7})}))};
    EXPECT_NE(renderer_
                  .render(diagnostics_,
                          ir_.namespace_node(ir_.strings.intern("example"),
                                             {ir_.declaration(adl_function), adl_call}))
                  .value()
                  .find("apply(widget, 7ULL);"),
              std::string::npos);
}

TEST_F(ExprTest, ResolvesArrayAliasElementsInTheirDeclarationScope) {
    auto const element{types_.named("Element")};
    auto const array{types_.template_type(types_.std.array, {element, types_.intern("1")})};
    auto const declarations{
        ir_.namespace_node(ir_.strings.intern("a"),
                           {ir_.using_declaration(ir_.strings.intern("Element"), types_.std.u16),
                            ir_.using_declaration(ir_.strings.intern("Values"), array)})};
    auto const use{
        ir_.namespace_node(ir_.strings.intern("b"),
                           {ir_.using_declaration(ir_.strings.intern("Element"), types_.std.u8),
                            ir_.variable(types_.named("a::Values", NameOrigin::global),
                                         ir_.name("values"),
                                         ir_.init_list({ir_.literal(std::uint64_t{256})}))})};
    auto const output{
        renderer_.render_nodes(diagnostics_, std::vector{declarations, use}, {}, 1).value()};
    EXPECT_NE(output.find("a::Values values{256};"), std::string::npos) << output;
}
namespace {

TEST_F(ExprTest, RequiresExplicitRawAndSupportsIndependentCopies) {
    static_assert(!std::is_convertible_v<std::string, Expr>);
    static_assert(!std::is_convertible_v<char const*, Expr>);
    auto original{ir_.call(ir_.name("lookup"), {ir_.named("value")})};
    auto copy{original};
    original = ir_.literal(false);

    expect_rendered(copy, "lookup(value)");
    expect_rendered(original, "false");
    EXPECT_EQ(copy.kind(), ExprKind::call);
}

TEST_F(ExprTest, RendersCallsCastsAndInitializerLists) {
    auto const lookup{ir_.call(
        ir_.name("get_name"),
        {ir_.scope_member(ir_.types.named("project::Mode", NameOrigin::global), "Ready")})};
    expect_rendered(ir_.init_list({lookup}, types_.intern("FString")),
                    "FString{get_name(project::Mode::Ready)}");
    expect_rendered(ir_.init_list({ir_.literal(1), ir_.literal(2)}), "{1, 2}");
    expect_rendered(ir_.init_list({}, types_.intern("FString")), "FString{}");
    expect_rendered(ir_.init_list({}), "{}");

    std::vector<Syntax> numbers{8, ir_.literal(1'234'567'890)};
    numbers.push_back(ir_.literal(-12345.5));
    numbers.push_back(ir_.literal(types_.std.u32, "0xFFu"));
    auto const numeric_array{
        types_.template_type(types_.std.array, {types_.std.f64, types_.intern("10")})};
    expect_rendered(ir_.init_list(numbers, numeric_array),
                    "std::array<double, 10>{\n    1234567890, 1234567890, 1234567890, 1234567890, "
                    "1234567890, 1234567890, 1234567890, 1234567890,\n    -12345.5, 0xFFu\n}");

    auto const long_callee{std::string(101, 'x')};
    auto const margin{ir_.init_list({ir_.named("control_padding")}, types_.intern("FMargin"))};
    expect_rendered(ir_.call(ir_.name(long_callee), {margin}),
                    long_callee + "(FMargin{control_padding})");

    auto const text{std::string(45, 'x')};
    auto const word{ir_.scope_member(types_.named("Mode"), text)};
    auto const mode_name{"Mode::" + text};
    expect_rendered(ir_.init_list({word, word}),
                    "{\n    " + mode_name + ",\n    " + mode_name + ",\n}");
    expect_rendered(ir_.init_list({word, ir_.literal(1), word}),
                    "{\n    " + mode_name + ",\n    1,\n    " + mode_name + ",\n}");

    auto const item{ir_.string_literal(text)};
    auto const quoted{"\"" + text + "\""};
    auto const pair{ir_.init_list({item, item})};
    expect_rendered(pair, "{" + quoted + ", " + quoted + "}");
    auto const array_type{
        types_.template_type(types_.std.array, {types_.std.string_view, types_.intern("2")})};
    expect_rendered(ir_.instance_member(array_type, ir_.strings.intern("items"), pair),
                    "std::array<std::string_view, 2> items{\n    " + quoted + ",\n    " + quoted +
                        ",\n};");
    auto const array{ir_.init_list({item, item}, types_.std.array)};
    expect_rendered(ir_.variable(types_.intern("auto"), "items", array),
                    "auto items{\n    std::array{\n        " + quoted + ",\n        " + quoted +
                        ",\n    },\n};");

    expect_rendered(ir_.static_cast_expr(types_.intern("int32"),
                                         ir_.scope_member(ir_.types.named("Mode"), "COUNT")),
                    "static_cast<int32>(Mode::COUNT)");
    expect_rendered(ir_.call(ir_.call(ir_.name("factory")), {ir_.literal(42)}), "factory()(42)");
}

TEST_F(ExprTest, PreservesBinaryGroupingAndPostfixBinding) {
    auto const inner{ir_.binary(BinaryOperator::equal, ir_.named("a"), ir_.named("b"))};
    expect_rendered(ir_.binary(BinaryOperator::equal, inner, ir_.named("c")), "a == b == c");
    expect_rendered(ir_.binary(BinaryOperator::equal, ir_.named("c"), inner), "c == (a == b)");
    expect_rendered(ir_.call(inner), "(a == b)()");
    expect_rendered(ir_.call(ir_.name("f"), {inner}), "f(a == b)");
    expect_rendered(ir_.static_cast_expr(types_.std.bool_, inner), "static_cast<bool>(a == b)");
}

TEST_F(ExprTest, RendersUnaryPointerAccessAndLogicalPrecedence) {
    auto const pointer{ir_.named("state")};
    auto const data{ir_.pointer_member_access(pointer, "data")};
    auto const missing{ir_.binary(BinaryOperator::logical_or,
                                  ir_.unary(UnaryOperator::logical_not, pointer),
                                  ir_.unary(UnaryOperator::logical_not, data))};
    expect_rendered(missing, "!state || !state->data");
    expect_rendered(ir_.unary(UnaryOperator::logical_not, missing), "!(!state || !state->data)");
    expect_rendered(ir_.call(ir_.name("test"), {missing}), "test(!state || !state->data)");
    expect_rendered(ir_.binary(BinaryOperator::equal, missing, ir_.literal(false)),
                    "(!state || !state->data) == false");
    expect_rendered(ir_.member_access(ir_.unary(UnaryOperator::dereference, pointer), "data"),
                    "(*state).data");
    expect_rendered(
        ir_.unary(UnaryOperator::address_of, ir_.unary(UnaryOperator::address_of, pointer)),
        "&(&state)");
    expect_rendered(ir_.binary(BinaryOperator::not_equal,
                               ir_.named("this"),
                               ir_.unary(UnaryOperator::address_of, ir_.named("other"))),
                    "this != &other");
    expect_rendered(
        ir_.binary(BinaryOperator::divide,
                   ir_.named("a"),
                   ir_.binary(BinaryOperator::multiply, ir_.named("b"), ir_.named("c"))),
        "a / (b * c)");
    auto const expression{
        ir_.unary(UnaryOperator::logical_not,
                  ir_.pointer_member_access(
                      ir_.named("state", {types_.dependency("state", "State.h")}), "data"))};
    auto const deps{collected_dependencies(ir_, expression)};
    ASSERT_EQ(deps.size(), 1);
    EXPECT_EQ(types_.dependency_header(deps.front()), "State.h");
}

TEST_F(ExprTest, PreservesBitwiseAndShiftPrecedence) {
    auto const value{ir_.named("value")};
    auto const bit{ir_.call(ir_.name("bit"), {ir_.named("field")})};
    auto const masked{ir_.binary(BinaryOperator::bitwise_and, value, bit)};
    expect_rendered(ir_.binary(BinaryOperator::not_equal, masked, ir_.literal(0)),
                    "(value & bit(field)) != 0");
    expect_rendered(
        ir_.binary(BinaryOperator::bitwise_and, value, ir_.unary(UnaryOperator::bitwise_not, bit)),
        "value & ~bit(field)");
    auto const combined{ir_.binary(BinaryOperator::bitwise_or, value, bit)};
    expect_rendered(ir_.binary(BinaryOperator::shift_left,
                               combined,
                               ir_.binary(BinaryOperator::add, ir_.named("index"), ir_.literal(1))),
                    "(value | bit(field)) << index + 1");
    expect_rendered(ir_.unary(UnaryOperator::bitwise_not, combined), "~(value | bit(field))");
    expect_rendered(ir_.member_call(combined, "test"), "(value | bit(field)).test()");
}

TEST_F(AstTest, RendersRefQualifiedMethodsAndInlineOutOfLineConstructors) {
    FunctionDefinition const spec{
        .name = ir_.name(ir_.strings.intern("view")),
        .return_type = types_.intern("View"),
        .return_syntax = ReturnSyntax::trailing,
        .exception_specification = {.kind = FunctionExceptionKind::noexcept_},
        .receiver = FunctionReceiver::const_lvalue};
    expect_rendered(ir_.declaration(ir_.add_function(spec)),
                    "auto view() const & noexcept -> View;");
    FunctionDefinition const rvalue_spec{
        .name = spec.name,
        .return_type = spec.return_type,
        .return_syntax = spec.return_syntax,
        .implementation = {.kind = FunctionImplementationKind::deleted},
        .exception_specification = spec.exception_specification,
        .receiver = FunctionReceiver::const_rvalue};
    expect_rendered(ir_.definition(ir_.add_function(rvalue_spec)),
                    "auto view() const && noexcept -> View = delete;");
    FunctionDefinition const constructor_spec{
        .name = ir_.name(ir_.strings.intern("View")),
        .kind = FunctionKind::constructor,
        .implementation = {.kind = FunctionImplementationKind::body, .body = {}},
        .flags = FunctionDefinition::inline_header_definition,
        .formatting = {.body_layout = FunctionBodyLayout::compact}};
    auto const constructor{
        ir_.definition(ir_.add_function(constructor_spec), ir_.types.intern("View"), {}, true)};
    expect_rendered(constructor, "inline View::View() {  }");
}

TEST_F(ExprTest, RendersSizeofAndPreservesArithmeticGrouping) {
    auto const a{ir_.named("a")};
    auto const b{ir_.named("b")};
    auto const c{ir_.named("c")};
    auto const sum{ir_.binary(BinaryOperator::add, a, b)};
    auto const product{ir_.binary(BinaryOperator::multiply, b, c)};
    expect_rendered(ir_.binary(BinaryOperator::multiply, sum, c), "(a + b) * c");
    expect_rendered(ir_.binary(BinaryOperator::add, a, product), "a + b * c");
    expect_rendered(ir_.binary(BinaryOperator::multiply, a, product), "a * (b * c)");
    expect_rendered(ir_.binary(BinaryOperator::add, a, ir_.binary(BinaryOperator::subtract, b, c)),
                    "a + (b - c)");
    expect_rendered(ir_.binary(BinaryOperator::multiply,
                               ir_.named("count"),
                               ir_.sizeof_type(types_.intern("Element"))),
                    "count * sizeof(Element)");
    expect_rendered(
        ir_.static_cast_expr(types_.std.int_, ir_.sizeof_type(types_.intern("Element"))),
        "static_cast<int>(sizeof(Element))");
}

TEST_F(ExprTest, CollectsSizeofTypeDependenciesThroughArithmetic) {
    auto const element{
        types_.intern("Element", {types_.dependency("Element", "Project/Element.h")})};
    FunctionDefinition const function{
        .name = ir_.name(ir_.strings.intern("bytes")),
        .return_type = types_.intern("auto"),
        .implementation = {
            .kind = FunctionImplementationKind::body,
            .body = {ir_.return_stmt(
                ir_.binary(BinaryOperator::multiply, ir_.literal(2), ir_.sizeof_type(element)))}}};
    auto const file{ir_.files.add(
        {.path = ir_.strings.intern("Example.h"),
         .nodes = {ir_.include_dependencies(), ir_.definition(ir_.add_function(function))}})};
    auto const output{CppRenderer{ir_}.render(diagnostics_, file).value()};
    expect_contains_all(output, {"#include \"Project/Element.h\"", "return 2 * sizeof(Element);"});
}

TEST_F(ExprTest, KeepsRawVerbatimAndProtectsNestedRawOperands) {
    Expr const raw_expr{ir_.raw_expr(types_.std.int_, "left, right")};
    expect_rendered(raw_expr, "left, right");
    expect_rendered(ir_.return_stmt(raw_expr), "return left, right;");
    expect_rendered(ir_.call(ir_.name("f"), {raw_expr}), "f((left, right))");
    expect_rendered(ir_.call(ir_.raw_expr(types_.std.int_, "*function_pointer")),
                    "(*function_pointer)()");
    expect_rendered(ir_.binary(BinaryOperator::equal, raw_expr, ir_.literal(0)),
                    "(left, right) == 0");
    expect_rendered(ir_.binary(BinaryOperator::equal, ir_.literal(0), raw_expr),
                    "0 == (left, right)");
    expect_rendered(ir_.static_cast_expr(types_.std.int_, raw_expr),
                    "static_cast<int>((left, right))");
    expect_rendered(ir_.init_list({raw_expr}), "{(left, right)}");
}

TEST_F(ExprTest, RendersMemberAccessAndSubscriptsWithPostfixBinding) {
    auto const other_values{ir_.member_access(ir_.named("other"), "values")};
    auto const element{ir_.subscript(other_values, ir_.named("index"))};
    expect_rendered(element, "other.values[index]");
    expect_rendered(ir_.member_call(element, "size"), "other.values[index].size()");
    expect_rendered(ir_.subscript(ir_.call(ir_.name("get_values")), ir_.named("index")),
                    "get_values()[index]");
    expect_rendered(
        ir_.member_call(ir_.named("values"), "set", {ir_.named("index"), ir_.literal(42)}),
        "values.set(index, 42)");
    auto const difference{
        ir_.binary(BinaryOperator::subtract, ir_.named("end"), ir_.named("count"))};
    expect_rendered(ir_.subscript(other_values, difference), "other.values[end - count]");
    expect_rendered(ir_.subscript(difference, ir_.named("index")), "(end - count)[index]");
    expect_rendered(ir_.member_access(difference, "value"), "(end - count).value");
    expect_rendered(ir_.member_access(ir_.raw_expr(types_.std.int_, "*pointer"), "value"),
                    "(*pointer).value");
    expect_rendered(ir_.subscript(ir_.raw_expr(types_.std.int_, "*pointer"),
                                  ir_.raw_expr(types_.std.int_, "first, last")),
                    "(*pointer)[(first, last)]");
}

TEST_F(ExprTest, PreservesSubtractionAndComparisonPrecedence) {
    auto const a{ir_.named("a")};
    auto const b{ir_.named("b")};
    auto const c{ir_.named("c")};
    auto const subtraction{ir_.binary(BinaryOperator::subtract, a, b)};
    auto const comparison{ir_.binary(BinaryOperator::greater_equal, a, b)};
    auto const equality{ir_.binary(BinaryOperator::equal, a, b)};

    expect_rendered(ir_.binary(BinaryOperator::subtract, subtraction, c), "a - b - c");
    expect_rendered(ir_.binary(BinaryOperator::subtract, c, subtraction), "c - (a - b)");
    expect_rendered(ir_.binary(BinaryOperator::greater_equal, subtraction, c), "a - b >= c");
    expect_rendered(ir_.binary(BinaryOperator::subtract, comparison, c), "(a >= b) - c");
    expect_rendered(ir_.binary(BinaryOperator::subtract, c, comparison), "c - (a >= b)");
    expect_rendered(ir_.binary(BinaryOperator::equal, comparison, c), "a >= b == c");
    expect_rendered(ir_.binary(BinaryOperator::greater_equal, equality, c), "(a == b) >= c");
    expect_rendered(ir_.binary(BinaryOperator::greater_equal, c, comparison), "c >= (a >= b)");
    expect_rendered(ir_.binary(BinaryOperator::greater, subtraction, c), "a - b > c");
    expect_rendered(ir_.binary(BinaryOperator::greater, equality, c), "(a == b) > c");
    expect_rendered(
        ir_.binary(BinaryOperator::greater, a, ir_.binary(BinaryOperator::greater, b, c)),
        "a > (b > c)");
    expect_rendered(ir_.binary(BinaryOperator::subtract, c, ir_.raw_expr(types_.std.int_, "a - b")),
                    "c - (a - b)");
}

TEST_F(ExprTest, CollectsMemberObjectAndSubscriptIndexDependencies) {
    auto const object{types_.dependency("get_rows", "Project/Rows.h")};
    auto const index{types_.dependency("get_index", "Project/Index.h")};
    auto const expression{
        ir_.subscript(ir_.member_access(ir_.call(ir_.name("get_rows", {object})), "values"),
                      ir_.call(ir_.name("get_index", {index})))};
    EXPECT_EQ(collected_dependencies(ir_, expression),
              (std::vector<TypeDependencyId>{object, index}));
    EXPECT_EQ(collected_dependencies(ir_, ir_.assignment(expression, ir_.literal(42))),
              (std::vector<TypeDependencyId>{object, index}));
}

TEST_F(ExprTest, RendersStringLiteralsWithoutChangingContents) {
    expect_rendered(ir_.string_literal(""), "\"\"");
    expect_rendered(ir_.string_literal("a\"b\\c\n\r\t"), R"("a\"b\\c\n\r\t")");
    expect_rendered(ir_.string_literal(std::string_view{"\0"
                                                        "7\001"
                                                        "f\177",
                                                        5}),
                    R"("\0007\001f\177")");
    expect_rendered(ir_.string_literal("caf\xc3\xa9"), "\"caf\xc3\xa9\"");
    expect_rendered(ir_.raw_string_literal(""), "R\"cpp()cpp\"");
    expect_rendered(ir_.raw_string_literal("(define name \"a\\b\")\n"),
                    "R\"cpp((define name \"a\\b\")\n)cpp\"");
    expect_rendered(ir_.raw_string_literal(")cpp\" )cpp0\""),
                    R"expected(R"cpp1()cpp" )cpp0")cpp1")expected");
    EXPECT_EQ(escape_cpp_string(std::string_view{"\0"
                                                 "7\001"
                                                 "f\177",
                                                 5}),
              "\\0007\\001f\\177");
}

TEST_F(ExprTest, CollectsDependenciesFromEveryOperandAndType) {
    auto const callee{types_.dependency("make", "Project/Make.h")};
    auto const left{types_.dependency("left", "Project/Left.h")};
    auto const right{types_.dependency("right", "Project/Right.h")};
    auto const cast_type{types_.dependency("Count", "Project/Count.h")};
    auto const list_type{types_.dependency("Value", "Project/Value.h")};
    auto const raw_dependency{types_.dependency("macro", "Project/Macro.h")};
    auto const expression{ir_.init_list(
        {ir_.call(
            ir_.name("make", {callee}),
            {ir_.binary(
                 BinaryOperator::equal, ir_.named("left", {left}), ir_.named("right", {right})),
             ir_.static_cast_expr(types_.intern("Count", {cast_type}),
                                  ir_.raw_expr(types_.std.int_, "MACRO", {raw_dependency}))})},
        types_.intern("Value", {list_type}))};

    EXPECT_EQ(
        collected_dependencies(ir_, expression),
        (std::vector<TypeDependencyId>{list_type, callee, left, right, cast_type, raw_dependency}));
}

TEST_F(ExprTest, StmtsCollectInitializersAndAssignmentOperands) {
    auto const make{types_.dependency("make", "Project/Make.h")};
    auto const target{types_.dependency("target", "Project/Target.h")};
    auto const expression{ir_.call(ir_.name("make", {make}))};
    EXPECT_EQ(collected_dependencies(ir_, ir_.expr_stmt(expression)),
              std::vector<TypeDependencyId>{make});
    EXPECT_EQ(collected_dependencies(ir_, ir_.return_stmt(expression)),
              std::vector<TypeDependencyId>{make});
    EXPECT_EQ(
        collected_dependencies(
            ir_,
            ir_.instance_member(types_.intern("auto"), ir_.strings.intern("value"), expression)),
        std::vector<TypeDependencyId>{make});
    EXPECT_EQ(
        collected_dependencies(
            ir_, ir_.variable(types_.intern("auto"), ir_.strings.intern("value"), expression)),
        std::vector<TypeDependencyId>{make});
    EXPECT_EQ(
        collected_dependencies(ir_, ir_.assignment(ir_.named("target", {target}), expression)),
        (std::vector<TypeDependencyId>{target, make}));
}

TEST_F(ExprTest, PreservesAbsentEmptyAndStructuredInitializers) {
    expect_rendered(ir_.instance_member(types_.std.int_, ir_.strings.intern("value")),
                    "int value;");
    expect_rendered(
        ir_.instance_member(types_.std.int_, ir_.strings.intern("value"), ir_.init_list({})),
        "int value{};");
    expect_rendered(
        ir_.instance_member(types_.std.int_, ir_.strings.intern("value"), ir_.literal(42)),
        "int value{42};");
    expect_rendered(ir_.variable(types_.std.int_, ir_.strings.intern("value"), ir_.init_list({})),
                    "int value{};");
    expect_rendered(ir_.variable(types_.intern("auto const"),
                                 ir_.strings.intern("value"),
                                 ir_.call(ir_.name("f"))),
                    "auto const value{f()};");
    expect_rendered(ir_.return_stmt(), "return;");
}

TEST_F(AstTest, RendersNestedControlFlowWithExplicitBreaksAndSpacing) {
    NodeListBuilder body{ir_};
    body.add(ir_.if_stmt(ir_.named("ready"),
                         ir_.block({ir_.return_stmt(ir_.literal(true))}),
                         ir_.block({ir_.expr_stmt(ir_.call(ir_.name("retry")))})),
             2)
        .add(ir_.break_stmt());
    NodeId const statement{ir_.switch_stmt(
        ir_.named("mode"),
        {ir_.switch_case(ir_.scope_member(ir_.types.named("Mode"), "Ready"),
                         ir_.block(body.build())),
         ir_.switch_case(std::nullopt, ir_.block({ir_.return_stmt(ir_.literal(false))}))})};

    EXPECT_EQ(CppRenderer{ir_}.render(diagnostics_, statement, {.indent_level = 1}).value(),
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
    expect_rendered(ir_.block({}), "{\n\n}");
    expect_rendered(ir_.block({ir_.return_stmt()}), "{\n    return;\n}");
    expect_rendered(ir_.if_stmt(ir_.named("ready"), ir_.block({})), "if (ready) {\n\n}");
    expect_rendered(ir_.switch_stmt(ir_.named("mode"), {}), "switch (mode) {\n}");
    expect_rendered(
        ir_.switch_stmt(ir_.named("mode"), {ir_.switch_case(std::nullopt, ir_.block({}))}),
        "switch (mode) {\ndefault: {\n\n}\n}");
}

TEST_F(AstTest, VisitsBothBranchesAndAllSwitchBodiesInOrder) {
    NodeId const branches{ir_.if_stmt(
        ir_.named("ready"), ir_.block({ir_.raw("then")}), ir_.block({ir_.raw("else")}))};
    NodeId const cases{
        ir_.switch_stmt(ir_.named("mode"),
                        {ir_.switch_case(ir_.literal(1), ir_.block({ir_.raw("one")})),
                         ir_.switch_case(ir_.literal(2), ir_.block({ir_.raw("two")})),
                         ir_.switch_case(std::nullopt, ir_.block({ir_.raw("default")}))})};
    std::vector<std::string> visited;
    auto visit = [&](NodeId const& node) {
        visited.push_back(CppRenderer{ir_}.render(diagnostics_, node).value());
    };
    ir_.for_each_child(branches, visit);
    ir_.for_each_child(cases, visit);
    EXPECT_EQ(visited, (std::vector<std::string>{"then", "else", "one", "two", "default"}));
}

TEST_F(AstTest, RendersUnbracedSwitchReturnsWithoutChangingOtherCases) {
    auto const selection{ir_.switch_stmt(
        ir_.named("field"),
        {ir_.switch_case(ir_.scope_member(ir_.types.named("Field"), "value"),
                         ir_.block({ir_.return_stmt(ir_.named("value"))}),
                         false),
         ir_.switch_case(std::nullopt, ir_.block({ir_.return_stmt(ir_.literal(0))}))})};
    EXPECT_EQ(
        CppRenderer{ir_}.render(diagnostics_, selection).value(),
        "switch (field) {\ncase Field::value:\n    return value;\ndefault: {\n    return 0;\n}\n}");
}

TEST_F(AstTest, CollectsDeepControlFlowDependenciesOnlyForDefinitions) {
    auto symbol = [&](std::string const& name) {
        auto const header{"Project/" + name + ".h"};
        return ir_.named(name, {types_.dependency(name, header)});
    };
    auto const body_call{ir_.call(symbol("body_only"), {symbol("argument_only")})};
    auto const selection{ir_.switch_stmt(
        symbol("switch_only"),
        {ir_.switch_case(symbol("case_only"), ir_.block({ir_.expr_stmt(body_call)})),
         ir_.switch_case(
             std::nullopt,
             ir_.block({ir_.block({ir_.expr_stmt(ir_.call(symbol("default_only")))})}))})};
    FunctionDefinition const spec{
        .name = ir_.name(ir_.strings.intern("f")),
        .return_type = types_.std.void_,
        .implementation = {
            .kind = FunctionImplementationKind::body,
            .body = {ir_.if_stmt(ir_.call(symbol("condition_only")),
                                 ir_.block({selection}),
                                 ir_.block({ir_.return_stmt(ir_.call(symbol("else_only")))}))}}};
    auto const published_spec{ir_.add_function(spec)};
    auto const file{
        ir_.files.add({.path = ir_.strings.intern("Example.h"),
                       .nodes = {ir_.include_dependencies(), ir_.declaration(published_spec)}})};
    EXPECT_EQ(renderer_.render(diagnostics_, file).value().find("Project/"), std::string::npos);

    ir_.files.set_nodes(file, {ir_.files.nodes(file).front(), ir_.definition(published_spec)});
    auto const output{renderer_.render(diagnostics_, file).value()};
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
    auto const symbol{types_.dependency("make", "Project/Make.h")};
    auto const value{types_.dependency("Value", "Project/Value.h")};
    auto const expression{ir_.call(ir_.name("make", {symbol, value}))};
    FunctionDefinition const function{.name = ir_.name(ir_.strings.intern("f")),
                                      .return_type = types_.intern("auto"),
                                      .implementation = {.kind = FunctionImplementationKind::body,
                                                         .body = {ir_.return_stmt(expression)}}};
    auto const file{ir_.files.add(
        {.path = ir_.strings.intern("Example.h"),
         .nodes = {
             ir_.include_dependencies(),
             ir_.instance_member(types_.intern("auto"), ir_.strings.intern("value"), expression),
             ir_.definition(ir_.add_function(function))}})};
    auto const output{CppRenderer{ir_}.render(diagnostics_, file).value()};
    for (auto const* header : {"Project/Make.h", "Project/Value.h"}) {
        EXPECT_NE(output.find(header), std::string::npos);
        EXPECT_EQ(output.find(header), output.rfind(header));
    }
}

} // namespace
} // namespace lispb::cpp
