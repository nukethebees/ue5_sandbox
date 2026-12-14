#include "cpp_ir_test.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/compiler_storage.h>
#include <lispb/cpp/access_indentation.h>
#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_file_flags.h>
#include <lispb/cpp/cpp_files.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_body_layout.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_flags.h>
#include <lispb/cpp/function_formatting.h>
#include <lispb/cpp/function_opening_brace_placement.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/function_requires_placement.h>
#include <lispb/cpp/function_template_placement.h>
#include <lispb/cpp/include.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/render_context.h>
#include <lispb/cpp/return_syntax.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace lispb::cpp {
using lispb::test_support::expect_contains_all;
namespace {

static_assert(!std::is_convertible_v<NodeId, RecordId>);
static_assert(
    !std::is_invocable_v<decltype(&CppIR::switch_case), CppIR&, std::optional<Expr>, NodeId, bool>);
static_assert(
    std::is_invocable_v<decltype(&CppIR::switch_case), CppIR&, std::optional<Expr>, BlockId, bool>);

TEST_F(AstTest, NodeListBuilderComposesSectionsAndSpacing) {
    NodeListBuilder section{ir_};
    section.add(ir_.instance_member(types_.intern("int32"), ir_.strings.intern("first")), 1)
        .add(ir_.instance_member(types_.intern("int32"), ir_.strings.intern("second")));

    NodeListBuilder builder{ir_};
    auto nodes{builder.add(ir_.access(lispb::LanguageKeyword::public_), 1)
                   .append(section.build())
                   .new_lines(2)
                   .add(ir_.instance_member(types_.intern("int32"), ir_.strings.intern("third")))
                   .build()};

    EXPECT_EQ(CppRenderer{ir_}.render_nodes(nodes, {}, 0),
              "public:\nint32 first;\nint32 second;\n\nint32 third;");
}

TEST_F(AstTest, RendersFriendDeclarations) {
    expect_rendered(ir_.friend_declaration(std::vector{ir_.strings.intern("FOwner"),
                                                       ir_.strings.intern("sim::LevelSim")}),
                    "friend class FOwner, sim::LevelSim;");
    expect_rendered(ir_.friend_declaration(std::vector{ir_.strings.intern("FValue")},
                                           lispb::LanguageKeyword::struct_),
                    "friend struct FValue;");
}

TEST_F(AstTest, RendersComments) {
    expect_rendered(ir_.line_comment("Lifetime"), "// Lifetime");
    expect_rendered(ir_.block_comment("****************************************"),
                    "/* **************************************** */");
}

TEST_F(AstTest, RendersStaticAssertionsWithOptionalMessages) {
    NodeId const without_message{ir_.static_assertion(ir_.store_text("sizeof(Value) == 16"), {})};
    NodeId const with_message{ir_.static_assertion(ir_.store_text("valid<Value>"),
                                                   ir_.store_text("Value must be \"valid\"."))};

    expect_rendered(without_message, "static_assert(sizeof(Value) == 16);");
    expect_rendered(with_message, R"(static_assert(valid<Value>, "Value must be \"valid\".");)");

    auto const dependency{ir_.types.dependency("a::valid", "a/validation.h")};
    auto const predicate{
        ir_.call(ir_.types.named("a::valid", NameOrigin::global, {dependency}), {})};
    auto const assertion{ir_.static_assertion(predicate)};
    auto const shadowed{ir_.add_record(
        {.name = ir_.name("Value"),
         .children = {ir_.instance_member(ir_.types.std.int_, ir_.strings.intern("valid")),
                      assertion}})};
    auto const output{
        renderer_.render(ir_.namespace_node(ir_.strings.intern("a"), {assertion, shadowed}))};
    expect_contains_all(output, {"static_assert(valid());", "static_assert(a::valid());"});
    EXPECT_EQ(collected_dependencies(ir_, assertion), std::vector<TypeDependencyId>{dependency});
}

TEST_F(AstTest, RendersTypedStmts) {
    expect_rendered(ir_.expr_stmt(ir_.raw_expr(types_.std.int_, "apply(value)")), "apply(value);");
    expect_rendered(ir_.return_stmt(ir_.raw_expr(types_.std.int_, "value")), "return value;");
    expect_rendered(ir_.return_stmt(), "return;");
    expect_rendered(ir_.assignment(ir_.raw_expr(types_.std.int_, "target"),
                                   ir_.raw_expr(types_.std.int_, "value")),
                    "target = value;");
    expect_rendered(ir_.variable(types_.intern("auto const"),
                                 ir_.strings.intern("count"),
                                 ir_.raw_expr(types_.std.int_, "values.Num()")),
                    "auto const count{values.Num()};");

    auto const left{ir_.named("left")};
    auto const right{ir_.named("right")};
    auto const comparison{ir_.binary(BinaryOperator::three_way, left, right)};
    expect_rendered(ir_.binary(BinaryOperator::less_equal, comparison, ir_.literal(0)),
                    "left <=> right <= 0");
    expect_rendered(ir_.binary(BinaryOperator::three_way,
                               ir_.binary(BinaryOperator::less_equal, left, right),
                               ir_.literal(0)),
                    "(left <= right) <=> 0");
    expect_rendered(ir_.unary(UnaryOperator::negate, comparison), "-(left <=> right)");

    auto const conjunction{ir_.binary(BinaryOperator::logical_and, left, right)};
    expect_rendered(ir_.binary(BinaryOperator::logical_or, conjunction, ir_.named("other")),
                    "(left && right) || other");
    expect_rendered(ir_.binary(BinaryOperator::logical_or, ir_.named("other"), conjunction),
                    "other || (left && right)");
    expect_rendered(ir_.binary(BinaryOperator::logical_or, conjunction, conjunction),
                    "(left && right) || (left && right)");
    expect_rendered(ir_.binary(BinaryOperator::logical_and, conjunction, ir_.named("other")),
                    "left && right && other");
}

TEST_F(AstTest, TypedStmtsReportDependencies) {
    auto const dependency{types_.dependency("FValue", "Project/Value.h")};

    EXPECT_EQ(collected_dependencies(
                  ir_, ir_.expr_stmt(ir_.raw_expr(types_.std.int_, "use_value()"), {dependency})),
              std::vector<TypeDependencyId>{dependency});
    EXPECT_EQ(collected_dependencies(
                  ir_, ir_.return_stmt(ir_.raw_expr(types_.std.int_, "FValue{}"), {dependency})),
              std::vector<TypeDependencyId>{dependency});
    EXPECT_EQ(collected_dependencies(ir_,
                                     ir_.assignment(ir_.raw_expr(types_.std.int_, "target"),
                                                    ir_.raw_expr(types_.std.int_, "FValue{}"),
                                                    {dependency})),
              std::vector<TypeDependencyId>{dependency});
    EXPECT_EQ(collected_dependencies(ir_,
                                     ir_.variable(types_.intern("FValue", {dependency}),
                                                  ir_.strings.intern("value"),
                                                  ir_.raw_expr(types_.std.int_, "make_value()"))),
              std::vector<TypeDependencyId>{dependency});
}

TEST_F(AstTest, RendersAccessSpecifiersWithExplicitIndentation) {
    auto const render_context{RenderContext{.indent_level = 1}};

    EXPECT_EQ(renderer_.render(ir_.access(lispb::LanguageKeyword::public_), render_context),
              "  public:");
    EXPECT_EQ(
        renderer_.render(ir_.access(lispb::LanguageKeyword::private_, AccessIndentation::normal),
                         render_context),
        "    private:");
    CppRenderer tab_renderer{ir_, "\t"};
    EXPECT_EQ(
        tab_renderer.render(ir_.access(lispb::LanguageKeyword::private_, AccessIndentation::normal),
                            render_context),
        "\tprivate:");
}

TEST_F(AstTest, RendersBraceInitialisedTree) {
    FunctionDefinition const getter{.name = ir_.name("get"),
                                    .return_type = types_.intern("int32"),
                                    .return_syntax = ReturnSyntax::trailing,
                                    .implementation = {.kind = FunctionImplementationKind::body,
                                                       .body = {ir_.raw("return value;")}},
                                    .receiver = FunctionReceiver::const_,
                                    .flags = FunctionDefinition::inline_header_definition};

    auto const value_record{ir_.add_record(
        {.name = ir_.name("FValue"),
         .children = {ir_.instance_member(types_.intern("int32"), ir_.strings.intern("value")),
                      ir_.header_function(ir_.add_function(getter))}})};
    auto const file{ir_.files.add(
        {.path = ir_.strings.intern("Example.h"),
         .nodes = {ir_.include(ir_.store_text("Example/Dependency.h"), IncludeStyle::quoted),
                   ir_.lines(2),
                   ir_.namespace_node(ir_.strings.intern("example"), {value_record})}})};

    EXPECT_EQ(CppRenderer{ir_}.render(file), R"(// This file is autogenerated. Do not edit by hand.
// Edit lispb/schema and regenerate it instead.

#pragma once

#include "Example/Dependency.h"

namespace example {
struct FValue {
    int32 value;

    auto get() const -> int32 {
        return value;
    }
};
} // namespace example
)");
}

TEST_F(AstTest, CollectsNestedTypeDependenciesOnceAndInGroups) {
    auto const element{types_.dependency("FElement", "Project/Element.h")};
    auto const array{
        types_.intern("TArray<FElement>",
                      {types_.dependency("TArray<FElement>", "Containers/Array.h"), element})};
    auto const file{ir_.files.add(
        {.path = ir_.strings.intern("Example.h"),
         .nodes = {
             ir_.include_dependencies(),
             ir_.lines(2),
             ir_.add_record(
                 {.name = ir_.name("FData"),
                  .children = {ir_.instance_member(array, ir_.strings.intern("first")),
                               ir_.instance_member(array, ir_.strings.intern("second"))}}),
         }})};

    auto const rendered{CppRenderer{ir_}.render(file)};
    EXPECT_EQ(rendered.find("Project/Element.h"), rendered.rfind("Project/Element.h"));
    EXPECT_EQ(rendered.find("Containers/Array.h"), rendered.rfind("Containers/Array.h"));
    EXPECT_LT(rendered.find("Containers/Array.h"), rendered.find("Project/Element.h"));
}

TEST_F(AstTest, SortsDependencyIncludes) {
    auto const array_type{
        types_.intern("TArray<int32>", {types_.dependency("TArray<int32>", "Containers/Array.h")})};
    auto const file{ir_.files.add(
        {.path = ir_.strings.intern("Example.h"),
         .nodes = {
             ir_.include_dependencies(),
             ir_.instance_member(types_.intern("FZ", {types_.dependency("FZ", "Project/Z.h")}),
                                 ir_.strings.intern("z")),
             ir_.instance_member(types_.intern("FA", {types_.dependency("FA", "Project/A.h")}),
                                 ir_.strings.intern("a")),
             ir_.instance_member(array_type, ir_.strings.intern("values"))}})};

    auto const rendered{CppRenderer{ir_}.render(file)};
    EXPECT_LT(rendered.find("Project/A.h"), rendered.find("Project/Z.h"));
    EXPECT_LT(rendered.find("Containers/Array.h"), rendered.find("Project/A.h"));
}

TEST_F(AstTest, RendersExplicitIncludesAtTheirNodeLocation) {
    CppFileFlags file_flags;
    file_flags.set_pragma_once(false);
    auto const file{ir_.files.add(
        {.path = ir_.strings.intern("Example.cpp"),
         .nodes =
             {
                 ir_.include(ir_.store_text("Project/Explicit.h"), IncludeStyle::quoted),
                 ir_.lines(2),
                 ir_.raw("int value;"),
             },
         .flags = file_flags})};

    auto const rendered{CppRenderer{ir_}.render(file)};
    EXPECT_LT(rendered.find("Project/Explicit.h"), rendered.find("int value;"));
    EXPECT_EQ(rendered.find("Project/Explicit.h"), rendered.rfind("Project/Explicit.h"));
}

TEST_F(AstTest, InfersSystemIncludesFromExtensionlessPaths) {
    EXPECT_TRUE(include_is_system("vector", IncludeStyle::inferred));
    EXPECT_FALSE(include_is_system("Project/Value.h", IncludeStyle::inferred));
    EXPECT_FALSE(include_is_system("vector", IncludeStyle::quoted));
    EXPECT_TRUE(include_is_system("Project/Value.h", IncludeStyle::system));
}

TEST_F(AstTest, VisitsChildrenForNestedAndDefinedNodes) {
    auto const structure{
        ir_.add_record({.name = ir_.name("FData"), .children = {ir_.raw("int value;")}})};
    NodeId const name_space{
        ir_.namespace_node(ir_.strings.intern("example"), {ir_.raw("int value;")})};
    FunctionDefinition const spec{
        .name = ir_.name("f"),
        .return_type = types_.std.void_,
        .implementation = {.kind = FunctionImplementationKind::body, .body = {ir_.raw("return;")}}};
    NodeId const function{ir_.definition(ir_.add_function(spec))};
    NodeId const declaration_node{ir_.declaration(ir_.add_function(
        FunctionDefinition{.name = ir_.name("f"), .return_type = types_.std.void_}))};
    NodeId const leaf{ir_.raw("int value;")};

    auto child_count = [&](NodeId const& node) {
        std::size_t count{};
        ir_.for_each_child(node, [&](NodeId const&) { ++count; });
        return count;
    };
    EXPECT_EQ(child_count(structure), 1);
    EXPECT_EQ(child_count(name_space), 1);
    EXPECT_EQ(child_count(function), 1);
    EXPECT_EQ(child_count(declaration_node), 0);
    EXPECT_EQ(child_count(leaf), 0);
}

TEST_F(AstTest, RendersClassInheritanceAndMemberInitializers) {
    auto const constructible{ir_.template_id(
        ir_.type_reference(ir_.types.std.is_constructible_v),
        {ir_.type_reference(types_.std.int_), ir_.type_reference(types_.intern("TArg"))})};
    auto const supports_value{ir_.constexpr_member(
        types_.std.bool_,
        ir_.strings.intern("supports_value"),
        constructible,
        ir_.template_declaration({ir_.type_template_parameter(ir_.strings.intern("TArg"))}))};
    auto const record{ir_.add_record(
        {.name = ir_.name("FDerived"),
         .kind = lispb::LanguageKeyword::class_,
         .children =
             {ir_.instance_member(types_.std.int_, ir_.strings.intern("value"), ir_.literal(42)),
              ir_.constexpr_member(types_.std.int_, ir_.strings.intern("answer"), ir_.literal(42)),
              supports_value},
         .bases = {types_.intern("FBase")},
         .export_specifier = ir_.strings.intern("PROJECT_API")})};
    auto const rendered{CppRenderer{ir_}.render(record)};
    auto const forward{ir_.forward_declaration(ir_.strings.intern("FDerived"),
                                               lispb::LanguageKeyword::class_,
                                               {},
                                               ir_.strings.intern("PROJECT_API"))};
    EXPECT_EQ(CppRenderer{ir_}.render(forward), "class PROJECT_API FDerived;");

    EXPECT_EQ(rendered,
              "class PROJECT_API FDerived : FBase {\n"
              "    int value{42};\n"
              "\n"
              "    static constexpr int answer{42};\n"
              "\n"
              "    template <typename TArg>\n"
              "    static constexpr bool "
              "supports_value{std::is_constructible_v<int, TArg>};\n"
              "};");
}

TEST_F(AstTest, RendersTemplatedConstrainedFunctions) {
    FunctionDefinition const spec{
        .name = ir_.name(ir_.strings.intern("append")),
        .return_type = types_.std.void_,
        .parameters = {ir_.parameter(types_.intern("Other const&"), ir_.strings.intern("other"))},
        .implementation = {.kind = FunctionImplementationKind::body,
                           .body = {ir_.raw("append_from(other);")}},
        .flags = FunctionDefinition::inline_header_definition,
        .template_declaration =
            ir_.template_declaration({ir_.type_template_parameter(ir_.strings.intern("Other"))}),
        .requires_clause = ir_.reference(
            ir_.template_id(ir_.name("Appendable"), {ir_.type_reference(types_.intern("Other"))}),
            types_.std.bool_)};

    auto const rendered{CppRenderer{ir_}.render(ir_.header_function(ir_.add_function(spec)))};
    expect_contains_all(
        rendered,
        {"template <typename Other>", "requires Appendable<Other>", "append_from(other);"});
}

TEST_F(AstTest, RendersTypedFunctionFormattingPolicies) {
    auto const function_template{
        ir_.template_declaration({ir_.type_template_parameter(ir_.strings.intern("TFunc"))})};
    auto make_definition = [&](TemplateId template_declaration, FunctionFormatting formatting) {
        return FunctionDefinition{.name = ir_.name("apply"),
                                  .return_type = types_.std.void_,
                                  .implementation = {.kind = FunctionImplementationKind::body,
                                                     .body = {ir_.raw("func();")}},
                                  .flags = FunctionDefinition::inline_header_definition,
                                  .template_declaration = template_declaration,
                                  .requires_clause = ir_.reference(
                                      ir_.template_id(ir_.name("Invocable"),
                                                      {ir_.type_reference(types_.intern("TFunc"))}),
                                      types_.std.bool_),
                                  .formatting = formatting};
    };
    auto const compact{
        make_definition(function_template,
                        {.body_layout = FunctionBodyLayout::compact,
                         .requires_placement = FunctionRequiresPlacement::trailing_same_line,
                         .template_placement = FunctionTemplatePlacement::same_line})};
    expect_rendered(
        ir_.add_record({.name = ir_.name(ir_.strings.intern("FValue")),
                        .children = {ir_.header_function(ir_.add_function(compact))}}),
        "struct FValue {\n"
        "    template <typename TFunc> void apply() requires Invocable<TFunc> { func(); }\n"
        "};");

    auto const prefixed{make_definition(
        function_template, {.requires_placement = FunctionRequiresPlacement::before_signature})};
    expect_rendered(ir_.add_record({.name = ir_.name(ir_.strings.intern("FValue")),
                                    .children = {ir_.header_function(ir_.add_function(prefixed))}}),
                    "struct FValue {\n"
                    "    template <typename TFunc>\n"
                    "        requires Invocable<TFunc>\n"
                    "    void apply() {\n"
                    "        func();\n"
                    "    }\n"
                    "};");

    auto const separate_brace{make_definition(
        {}, {.opening_brace_placement = FunctionOpeningBracePlacement::separate_line})};
    expect_rendered(
        ir_.add_record({.name = ir_.name(ir_.strings.intern("FValue")),
                        .children = {ir_.header_function(ir_.add_function(separate_brace))}}),
        "struct FValue {\n"
        "    void apply()\n"
        "        requires Invocable<TFunc>\n"
        "    {\n"
        "        func();\n"
        "    }\n"
        "};");
}

TEST_F(AstTest, RendersConstrainedStructuresAndSpecialMembers) {
    auto const dependency{types_.dependency("check", "CoreMinimal.h")};
    FunctionDefinition const constructor{
        .name = ir_.name("TFixedData"),
        .kind = FunctionKind::constructor,
        .implementation = {.kind = FunctionImplementationKind::defaulted},
        .exception_specification = {.kind = FunctionExceptionKind::noexcept_}};

    FunctionDefinition const apply{
        .name = ir_.name("apply"),
        .return_type = types_.std.void_,
        .parameters = {ir_.parameter(types_.intern("TFunc&&"), ir_.strings.intern("func"))},
        .implementation = {.kind = FunctionImplementationKind::body, .body = {ir_.raw("func();")}},
        .flags = FunctionDefinition::inline_header_definition,
        .template_declaration =
            ir_.template_declaration({ir_.type_template_parameter(ir_.strings.intern("TFunc"))}),
        .formatting = FunctionFormatting{
            .body_layout = FunctionBodyLayout::compact,
            .template_placement = FunctionTemplatePlacement::same_line,
        }};

    auto const structure{ir_.add_record(
        {.name = ir_.name("TFixedData"),
         .children = {ir_.declaration(ir_.add_function(constructor)),
                      ir_.lines(1),
                      ir_.header_function(ir_.add_function(apply)),
                      ir_.lines(2),
                      ir_.access(lispb::LanguageKeyword::private_)},
         .template_declaration = ir_.template_declaration(
             {ir_.value_template_parameter(types_.std.int_, ir_.strings.intern("Capacity"))}),
         .requires_clause = ir_.parenthesized(
             ir_.binary(BinaryOperator::greater_equal, ir_.named("Capacity"), ir_.literal(0))),
         .dependencies = {dependency}})};

    EXPECT_EQ(CppRenderer{ir_}.render(structure),
              "template <int Capacity>\n"
              "    requires (Capacity >= 0)\n"
              "struct TFixedData {\n"
              "    TFixedData() noexcept = default;\n"
              "    template <typename TFunc> void apply(TFunc&& func) { func(); }\n\n"
              "  private:\n"
              "};");
    EXPECT_EQ(collected_dependencies(ir_, structure), std::vector<TypeDependencyId>{dependency});
}

TEST_F(AstTest, RawNodesReportExplicitDependencies) {
    auto const dependency{types_.dependency("FValue", "Project/Value.h")};
    NodeId const node{ir_.raw("use_value();", {dependency})};

    EXPECT_EQ(collected_dependencies(ir_, node), std::vector<TypeDependencyId>{dependency});
}

TEST_F(AstTest, RendersDeclarationsAndOutOfLineDefinitionsFromOneSpec) {
    FunctionDefinition const function{
        .name = ir_.name("set"),
        .return_type = types_.std.void_,
        .parameters = {ir_.parameter(
            types_.intern("int32 const"), ir_.strings.intern("value"), ir_.literal(0))},
        .implementation = {.kind = FunctionImplementationKind::body,
                           .body = {ir_.raw("stored = value;")}},
        .exception_specification = {.kind = FunctionExceptionKind::noexcept_}};

    auto const published_function{ir_.add_function(function)};
    expect_rendered(ir_.declaration(published_function),
                    "void set(int32 const value = 0) noexcept;");
    expect_rendered(ir_.definition(published_function, types_.intern("FValue")),
                    "void FValue::set(int32 const value) noexcept {\n"
                    "    stored = value;\n"
                    "}");
}

TEST_F(AstTest, CollectsTrailingReturnTypeDependencies) {
    auto const dependency{types_.dependency("FResult", "Project/Result.h")};
    FunctionDefinition const spec{.name = ir_.name("make"),
                                  .return_type = types_.intern("FResult", {dependency}),
                                  .return_syntax = ReturnSyntax::trailing};
    NodeId const function{ir_.declaration(ir_.add_function(spec))};

    EXPECT_EQ(CppRenderer{ir_}.render(function), "auto make() -> FResult;");
    EXPECT_EQ(collected_dependencies(ir_, function), std::vector<TypeDependencyId>{dependency});
}

TEST_F(AstTest, CollectsOpaqueDeclarationDependenciesWithoutIncludingTheBody) {
    auto const requirement{types_.dependency("SupportsValue", "Project/Requirement.h")};
    auto const implementation{types_.dependency("apply", "Project/Implementation.h")};
    FunctionDefinition const spec{
        .name = ir_.name("use"),
        .return_type = types_.std.void_,
        .parameters = {ir_.parameter(types_.intern("T const&"), ir_.strings.intern("value"))},
        .implementation = {.kind = FunctionImplementationKind::body,
                           .body = {ir_.expr_stmt(ir_.call(ir_.name("apply", {implementation}),
                                                           {ir_.named("value")}))}},
        .template_declaration =
            ir_.template_declaration({ir_.type_template_parameter(ir_.strings.intern("T"))}),
        .requires_clause = ir_.reference(ir_.template_id(ir_.name("SupportsValue", {requirement}),
                                                         {ir_.type_reference(types_.intern("T"))}),
                                         types_.std.bool_)};
    auto const published_spec{ir_.add_function(spec)};
    auto const file{
        ir_.files.add({.path = ir_.strings.intern("Example.h"),
                       .nodes = {ir_.include_dependencies(), ir_.declaration(published_spec)}})};
    auto const header{renderer_.render(file)};
    EXPECT_TRUE(header.contains("#include \"Project/Requirement.h\""));
    EXPECT_FALSE(header.contains("Project/Implementation.h"));
    EXPECT_TRUE(header.contains("requires SupportsValue<T>"));

    ir_.files.set_nodes(file, {ir_.files.nodes(file).front(), ir_.definition(published_spec)});
    auto const source{renderer_.render(file)};
    expect_contains_all(
        source, {"#include \"Project/Requirement.h\"", "#include \"Project/Implementation.h\""});
    EXPECT_EQ(source.find("Project/Requirement.h"), source.rfind("Project/Requirement.h"));
}

TEST_F(AstTest, RendersQualifiedTrailingReturnAndDefaultedConstructor) {
    FunctionFlags function_flags;
    function_flags.set_is_constexpr(true);
    FunctionDefinition const function{.name = ir_.name("qualified_placeholder_return"),
                                      .return_type = types_.intern("int32"),
                                      .return_syntax = ReturnSyntax::trailing,
                                      .receiver = FunctionReceiver::static_,
                                      .flags = function_flags};
    expect_rendered(ir_.declaration(ir_.add_function(function)),
                    "static constexpr auto qualified_placeholder_return() -> int32;");

    FunctionDefinition const constructor{
        .name = ir_.name("FValue"),
        .kind = FunctionKind::constructor,
        .implementation = {.kind = FunctionImplementationKind::defaulted}};
    expect_rendered(ir_.definition(ir_.add_function(constructor), ir_.types.intern("FValue")),
                    "FValue::FValue() = default;");

    auto const dependency{types_.dependency("a::make_value", "a/value.h")};
    auto const factory{
        ir_.call(types_.named("a::make_value", NameOrigin::global, {dependency}), {})};
    FunctionDefinition const initialized{
        .name = ir_.name("Initialized"),
        .kind = FunctionKind::constructor,
        .parameters = {ir_.parameter(ir_.types.std.int_, "make_value")},
        .implementation = {.kind = FunctionImplementationKind::body,
                           .body = {},
                           .initializers = {ir_.member_initializer(ir_.strings.intern("value_"),
                                                                   factory)}},
        .flags = FunctionDefinition::header_definition};
    auto const published_initialized{ir_.add_function(initialized)};
    auto const record{ir_.add_record(
        {.name = ir_.name("Initialized"),
         .children = {ir_.header_function(published_initialized),
                      ir_.instance_member(types_.std.int_, ir_.strings.intern("value_"))}})};
    auto const output{renderer_.render(ir_.namespace_node(ir_.strings.intern("a"), {record}))};
    EXPECT_TRUE(output.contains("value_{a::make_value()}")) << output;
    EXPECT_EQ(collected_dependencies(ir_, ir_.header_function(published_initialized)),
              std::vector<TypeDependencyId>{dependency});
    EXPECT_TRUE(collected_dependencies(ir_, ir_.declaration(published_initialized)).empty());
}

TEST_F(AstTest, RejectsOutOfLineDeletedFunction) {
    FunctionDefinition const function{
        .name = ir_.name("removed"),
        .return_type = ir_.types.std.void_,
        .implementation = {.kind = FunctionImplementationKind::deleted}};
    EXPECT_THROW(ir_.definition(ir_.add_function(function), ir_.types.intern("FValue")),
                 std::invalid_argument);
}

TEST_F(AstTest, RendersForwardUsingAndFilePolicyNodes) {
    CppFileFlags file_flags;
    file_flags.set_pragma_once(false);
    file_flags.set_clang_format_off(true);
    auto const file{ir_.files.add(
        {.path = ir_.strings.intern("Example.cpp"),
         .nodes =
             {
                 ir_.forward_declaration(ir_.strings.intern("FValue"),
                                         lispb::LanguageKeyword::struct_),
                 ir_.lines(1),
                 ir_.using_declaration(ir_.strings.intern("Value"), types_.intern("FValue")),
             },
         .flags = file_flags,
         .prologue = {ir_.strings.intern("// prologue")},
         .epilogue = {ir_.strings.intern("// epilogue")}})};

    auto const rendered{CppRenderer{ir_}.render(file)};
    EXPECT_TRUE(rendered.starts_with("// clang-format off\n"));
    EXPECT_FALSE(rendered.contains("#pragma once"));
    expect_contains_all(rendered,
                        {"// prologue\n\nstruct FValue;\nusing Value = FValue;",
                         "// epilogue\n// clang-format on\n"});
}

TEST_F(AstTest, AppliesStaticAndDefaultArgumentRulesToFunctionForms) {
    FunctionDefinition const function{
        .name = ir_.name("make"),
        .return_type = types_.intern("int32"),
        .parameters = {ir_.parameter(
            types_.intern("int32 const"), ir_.strings.intern("value"), ir_.literal(7))},
        .implementation = {.kind = FunctionImplementationKind::body,
                           .body = {ir_.return_stmt(ir_.raw_expr(types_.std.int_, "value"))}},
        .receiver = FunctionReceiver::static_,
        .flags = FunctionDefinition::inline_header_definition};

    auto const published_function{ir_.add_function(function)};
    expect_rendered(ir_.add_record({.name = ir_.name("FValue"),
                                    .children = {ir_.header_function(published_function)}}),
                    "struct FValue {\n"
                    "    static int32 make(int32 const value = 7) {\n"
                    "        return value;\n"
                    "    }\n"
                    "};");
    expect_rendered(ir_.definition(published_function, ir_.types.intern("FValue")),
                    "int32 FValue::make(int32 const value) {\n"
                    "    return value;\n"
                    "}");
}

TEST_F(AstTest, RendersEmptyEnumsWithoutAnEnumerator) {

    expect_rendered(ir_.enumeration(ir_.strings.intern("Empty"), {}, {}),
                    "enum class Empty {\n\n};");
    expect_rendered(ir_.enumeration(ir_.strings.intern("Empty"), {}, {}, {}, false),
                    "enum Empty {\n\n};");
}

TEST_F(AstTest, RendersEnumsAndExportedFreeFunctions) {
    auto const value{
        ir_.enumeration(ir_.strings.intern("EMode"),
                        types_.intern("uint8", {types_.dependency("uint8", "CoreMinimal.h")}),
                        {
                            ir_.enumerator(ir_.strings.intern("First"), ir_.literal(1)),
                            ir_.enumerator(ir_.strings.intern("Second")),
                        },
                        ir_.strings.intern("PROJECT_API"))};

    expect_rendered(value,
                    "enum class PROJECT_API EMode : uint8 {\n"
                    "    First = 1,\n"
                    "    Second,\n"
                    "};");
    FunctionDefinition const function{
        .name = ir_.name("to_string_view"),
        .return_type = types_.intern("FStringView"),
        .return_syntax = ReturnSyntax::trailing,
        .implementation = {.kind = FunctionImplementationKind::body, .body = {}},
        .export_specifier = ir_.strings.intern("PROJECT_API")};
    auto const published_function{ir_.add_function(function)};
    expect_rendered(ir_.declaration(published_function),
                    "PROJECT_API auto to_string_view() -> FStringView;");
    expect_rendered(ir_.definition(published_function),
                    "auto to_string_view() -> FStringView {\n\n}");
    expect_rendered(ir_.namespace_node(ir_.strings.intern(""), {ir_.raw("int value;")}),
                    "namespace {\nint value;\n} // namespace");
}

struct NamespaceCase {
    std::string_view current;
    std::string_view target;
    std::string_view expected;
    std::vector<std::string_view> hidden;
};

auto in_namespace(CppIR& ir, std::string_view name, NodeId node, bool nested = false) -> NodeId {
    if (!nested) {
        return ir.namespace_node(ir.strings.intern(name), {node});
    }
    auto const separator{name.find("::")};
    return separator == std::string_view::npos
             ? ir.namespace_node(ir.strings.intern(name), {node})
             : ir.namespace_node(ir.strings.intern(name.substr(0, separator)),
                                 {in_namespace(ir, name.substr(separator + 2), node, true)});
}

class NamespaceRendering : public testing::TestWithParam<NamespaceCase> {};

TEST_P(NamespaceRendering, ShortensOnlyVisibleNamespaceComponents) {
    auto const& test{GetParam()};
    for (auto const nested : {false, true}) {
        CompilerTestContext ctx;
        auto& ir{ctx.ir};
        auto& types{ir.types};
        NodeListBuilder members{ir};
        for (auto const name : test.hidden) {
            members.add(ir.instance_member(types.std.int_, ir.strings.intern(name)));
        }
        members.add(ir.instance_member(types.named(test.target, NameOrigin::global),
                                       ir.strings.intern("value")));
        auto const record{ir.add_record({.name = ir.name("Holder"), .children = members.build()})};
        auto const output{CppRenderer{ir}.render(in_namespace(ir, test.current, record, nested))};
        EXPECT_NE(output.find(std::string{test.expected} + " value;"), std::string::npos) << output;
    }
}

INSTANTIATE_TEST_SUITE_P(
    Namespaces,
    NamespaceRendering,
    testing::Values(NamespaceCase{"a::b", "a::b::Token", "Token", {}},
                    NamespaceCase{"a::b", "a::Token", "Token", {}},
                    NamespaceCase{"a::b", "a::c::Token", "c::Token", {}},
                    NamespaceCase{"a::b", "other::Token", "other::Token", {}},
                    NamespaceCase{"a::bee", "a::b::Token", "b::Token", {}},
                    NamespaceCase{"a::b", "a::b::Token::Nested", "Token::Nested", {}},
                    NamespaceCase{"a::b", "a::b::Token", "b::Token", {"Token"}},
                    NamespaceCase{"a::b", "a::Token", "a::Token", {"Token"}},
                    NamespaceCase{"a::b", "a::c::Token", "a::c::Token", {"c"}},
                    NamespaceCase{"a::b", "a::b::Token", "::a::b::Token", {"Token", "b", "a"}},
                    NamespaceCase{"a::b", "::a::b::Token", "::a::b::Token", {}}));

TEST_F(AstTest, RestoresNamespaceContextAndRetainsAnonymousLookup) {
    auto const type{ir_.types.named("a::b::Token", NameOrigin::global)};
    auto const member{ir_.variable(type, "value")};
    auto const local{
        in_namespace(ir_, "a::b", ir_.namespace_node(ir_.strings.intern(""), {member}))};
    auto const output{renderer_.render_nodes(std::vector<NodeId>{local, member}, {}, 1)};
    EXPECT_TRUE(output.contains("namespace {\nToken value{};"));
    EXPECT_TRUE(output.ends_with("a::b::Token value{};"));
    expect_rendered(member, "a::b::Token value{};");
    expect_rendered(local, renderer_.render(local));
}

TEST_F(AstTest, OmitsImportsIntoTheirOwningNamespaceAndRetainsOtherImports) {
    auto const dependency{ir_.types.dependency("a::lookup", "Lookup.h")};
    auto const imported{
        ir_.using_import(ir_.types.named("a::lookup", NameOrigin::global, {dependency}))};
    expect_rendered(in_namespace(ir_, "a", imported), "namespace a {\n\n} // namespace a");
    EXPECT_NE(renderer_.render(in_namespace(ir_, "b", imported)).find("using a::lookup;"),
              std::string::npos);
    EXPECT_NE(renderer_.render(in_namespace(ir_, "a::nested", imported)).find("using a::lookup;"),
              std::string::npos);
    EXPECT_EQ(collected_dependencies(ir_, imported), std::vector{dependency});
}

TEST_F(AstTest, RetainsTypeStructureAndPoliciesAcrossCompositionAndDependencies) {
    auto const dependency{types_.dependency("a::Token", "Token.h")};
    auto const registered{types_.add("a::Token", {dependency}, lispb::LanguageKeyword::value)};
    auto const named{types_.reference(registered)};
    auto const pointer{types_.decorate(named, "", " const*")};
    auto const array{types_.template_type(types_.std.array, {pointer, types_.intern("2")})};
    auto const copied{types_.with_dependencies(pointer, std::vector{dependency})};
    auto const emit = [&](CppTypeId type) {
        return CppRenderer{ir_}.render(in_namespace(ir_, "a", ir_.variable(type, "value")));
    };
    EXPECT_NE(emit(array).find("std::array<Token const*, 2> value{};"), std::string::npos);
    EXPECT_NE(emit(copied).find("Token const* value{};"), std::string::npos);
    EXPECT_EQ(types_.spelling(array), "std::array<a::Token const*, 2>");
    EXPECT_EQ(types_.parameter_passing(copied), lispb::LanguageKeyword::value);
    EXPECT_EQ(collected_dependencies(ir_, ir_.variable(array, "value")),
              (std::vector{types_.dependency("std::array", "array"), dependency}));
    EXPECT_EQ(types_.template_type(types_.std.array, {pointer, types_.intern("2")}), array);
    EXPECT_EQ(types_.derive(named, types_.spelling(named)), named);
    EXPECT_NE(named, types_.intern("a::Token", {dependency}, lispb::LanguageKeyword::value));
    EXPECT_NE(emit(types_.intern("a::Token")).find("a::Token value{};"), std::string::npos);
}

TEST_F(AstTest, PreservesQualificationAcrossOpaqueScopesUnlessBindingsAreProvided) {
    auto const raw{ir_.raw("using Hidden = int;")};
    auto const member{ir_.instance_member(ir_.types.named("a::Token", NameOrigin::global),
                                          ir_.strings.intern("value"))};
    auto const record{ir_.add_record({.name = ir_.name("Holder"), .children = {raw, member}})};
    auto const wrapped{in_namespace(ir_, "a", record)};
    EXPECT_NE(renderer_.render(wrapped).find("a::Token value;"), std::string::npos);
    ir_.set_scope_bindings(raw, std::vector{ir_.strings.intern("Hidden")});
    EXPECT_NE(renderer_.render(wrapped).find("\n    Token value;"), std::string::npos);
    auto const derived{ir_.add_record({.name = ir_.get_view(record).name,
                                       .children = {raw, member},
                                       .bases = {ir_.types.intern("ExternalBase")}})};
    EXPECT_NE(renderer_.render(in_namespace(ir_, "a", derived)).find("a::Token value;"),
              std::string::npos);
}

TEST_F(AstTest, AccountsForReopenedAndAnonymousNamespaceBindings) {
    auto const token{ir_.types.named("a::Token", NameOrigin::global)};
    auto const declaration{ir_.add_record({.name = ir_.name("Token")})};
    auto const member{ir_.variable(token, "value")};
    for (auto const nested : {false, true}) {
        for (auto const anonymous : {false, true}) {
            auto const binding{anonymous ? ir_.namespace_node(ir_.strings.intern(""), {declaration})
                                         : static_cast<NodeId>(declaration)};
            std::vector<NodeId> const original{in_namespace(ir_, "a::b", binding, nested),
                                               ir_.lines(2),
                                               in_namespace(ir_, "a::b", member, nested)};
            auto const original_text{renderer_.render_nodes(original, {}, 1)};
            auto const file{
                ir_.files.add({.path = ir_.strings.intern("Reopened.h"), .nodes = original})};
            ir_.merge_adjacent_namespaces(file);

            auto const output{renderer_.render(file)};
            EXPECT_TRUE(output.contains("a::Token value{};")) << output;
            ASSERT_EQ(ir_.files.nodes(file).size(), 1);
            auto const merged{ir_.files.nodes(file).front()};
            EXPECT_NE(merged, original.front());
            if (nested) {
                std::vector<NodeId> children;
                ir_.for_each_child(merged, [&](NodeId child) { children.push_back(child); });
                ASSERT_EQ(children.size(), 1);
            }
            EXPECT_EQ(renderer_.render_nodes(original, {}, 1), original_text);

            ir_.merge_adjacent_namespaces(file);
            ASSERT_EQ(ir_.files.nodes(file).size(), 1);
            EXPECT_EQ(ir_.files.nodes(file).front(), merged);
            EXPECT_EQ(renderer_.render(file), output);
        }
    }

    for (auto const separator : {ir_.line_comment("boundary"),
                                 ir_.raw("#pragma once"),
                                 static_cast<NodeId>(declaration),
                                 in_namespace(ir_, "other", member)}) {
        std::vector<NodeId> const original{in_namespace(ir_, "a", declaration),
                                           ir_.lines(2),
                                           separator,
                                           ir_.lines(2),
                                           in_namespace(ir_, "a", member)};
        auto const file{
            ir_.files.add({.path = ir_.strings.intern("Separated.h"), .nodes = original})};
        ir_.merge_adjacent_namespaces(file);
        auto const roots{ir_.files.nodes(file)};
        EXPECT_EQ((std::vector<NodeId>{roots.begin(), roots.end()}), original);
    }
}

TEST_F(AstTest, UsesTemplateAndMemberScopesInSignaturesAndExpressions) {
    auto const token{ir_.types.named("a::Token", NameOrigin::global)};
    FunctionDefinition const make{
        .name = ir_.name("make"),
        .return_type = token,
        .parameters = {ir_.parameter(token, "argument")},
        .implementation = {.kind = FunctionImplementationKind::body,
                           .body = {ir_.return_stmt(ir_.init_list({}, token))}}};
    auto const published_make{ir_.add_function(make)};
    auto const record{ir_.add_record(
        {.name = ir_.name("Holder"),
         .children = {ir_.using_declaration(ir_.strings.intern("Token"), ir_.types.std.int_),
                      ir_.declaration(published_make)}})};
    auto const definition{ir_.definition(published_make, ir_.types.intern("Holder"))};
    auto const output{renderer_.render_nodes(
        std::vector<NodeId>{in_namespace(ir_, "a", record), in_namespace(ir_, "a", definition)},
        {},
        1)};
    expect_contains_all(output,
                        {"a::Token make(a::Token argument);",
                         "Token Holder::make(a::Token argument)",
                         "return a::Token{};"});

    FunctionDefinition const template_function{
        .name = ir_.name("use"),
        .return_type = token,
        .return_syntax = ReturnSyntax::trailing,
        .implementation = {.kind = FunctionImplementationKind::body,
                           .body = {ir_.variable(token, "value", ir_.init_list({}, token)),
                                    ir_.expr_stmt(ir_.sizeof_type(token)),
                                    ir_.return_stmt(
                                        ir_.static_cast_expr(token, ir_.named("value")))}},
        .template_declaration =
            ir_.template_declaration({ir_.type_template_parameter(ir_.strings.intern("Token"))})};
    auto const templated{renderer_.render(
        in_namespace(ir_, "a", ir_.definition(ir_.add_function(template_function), {}, {}, true)))};
    for (auto const expected : {"-> a::Token",
                                "a::Token value{a::Token{}};",
                                "sizeof(a::Token)",
                                "static_cast<a::Token>"}) {
        EXPECT_NE(templated.find(expected), std::string::npos) << templated;
    }
}

TEST_F(AstTest, DistinguishesDeclarationsWhenNodesAreReusedAcrossNamespaces) {
    auto const alias{ir_.using_declaration(ir_.strings.intern("Token"), ir_.types.std.int_)};
    auto const record{ir_.add_record(
        {.name = ir_.name("Holder"),
         .children = {ir_.instance_member(ir_.types.named("a::Token", NameOrigin::global),
                                          ir_.strings.intern("value"))}})};
    auto const output{CppRenderer{ir_}.render_nodes(
        std::vector{ir_.namespace_node(ir_.strings.intern("a"), {alias, record}),
                    ir_.namespace_node(ir_.strings.intern("b"), {alias, record})},
        {},
        1)};

    EXPECT_TRUE(
        output.contains("namespace a {\nusing Token = int;\n\nstruct Holder {\n    Token value;"))
        << output;
    EXPECT_TRUE(output.contains(
        "namespace b {\nusing Token = int;\n\nstruct Holder {\n    a::Token value;"))
        << output;
}

TEST_F(AstTest, TracksLocalHidingAtTheDeclarationAndRestoresEnclosingLookup) {
    auto const token{ir_.types.named("a::Token", NameOrigin::global)};
    FunctionDefinition const function{
        .name = ir_.name("use"),
        .return_type = ir_.types.std.void_,
        .implementation = {.kind = FunctionImplementationKind::body,
                           .body = {ir_.variable(token, "before"),
                                    ir_.block({ir_.variable(ir_.types.std.int_, "Token"),
                                               ir_.variable(token, "inside")}),
                                    ir_.variable(token, "after"),
                                    ir_.variable(ir_.types.std.int_, "Token"),
                                    ir_.variable(token, "hidden")}}};
    auto const output{CppRenderer{ir_}.render(
        in_namespace(ir_, "a", ir_.definition(ir_.add_function(function))))};

    for (auto const expected :
         {"Token before{};", "a::Token inside{};", "Token after{};", "a::Token hidden{};"}) {
        EXPECT_NE(output.find(expected), std::string::npos) << output;
    }
}

TEST_F(AstTest, ResolvesNestedClassOwnersAndForwardDeclaredInjectedNames) {
    auto const token{ir_.types.named("a::Token", NameOrigin::global)};
    FunctionDefinition const make{
        .name = ir_.name("make"),
        .return_type = token,
        .parameters = {ir_.parameter(token, "value")},
        .implementation = {.kind = FunctionImplementationKind::body,
                           .body = {ir_.return_stmt(ir_.init_list({}, token))}}};
    auto const published_make{ir_.add_function(make)};
    auto const inner{ir_.add_record(
        {.name = ir_.name("Inner"),
         .children = {ir_.using_declaration(ir_.strings.intern("Token"), ir_.types.std.int_),
                      ir_.declaration(published_make)}})};
    auto const outer{ir_.add_record({.name = ir_.name("Outer"), .children = {inner}})};
    auto const self{ir_.add_record(
        {.name = ir_.name("Self"),
         .children = {ir_.instance_member(
             ir_.types.decorate(ir_.types.named("a::Self", NameOrigin::global), "", " const*"),
             ir_.strings.intern("next"))}})};
    auto const output{CppRenderer{ir_}.render(
        ir_.namespace_node(ir_.strings.intern("a"),
                           {outer,
                            ir_.definition(published_make, ir_.types.intern("Outer::Inner")),
                            ir_.forward_declaration(ir_.strings.intern("Self")),
                            self}))};

    EXPECT_TRUE(output.contains("Token Outer::Inner::make(a::Token value)")) << output;
    EXPECT_TRUE(output.contains("return a::Token{};")) << output;
    EXPECT_TRUE(output.contains("Self const* next;")) << output;
}

TEST_F(AstTest, KeepsTemplateHeadersIndependentOfFunctionParameters) {
    auto const token{ir_.types.named("a::Token", NameOrigin::global)};
    FunctionDefinition const function{
        .name = ir_.name("use"),
        .return_type = token,
        .return_syntax = ReturnSyntax::trailing,
        .parameters = {ir_.parameter(token, "Token"), ir_.parameter(token, "other")},
        .template_declaration = ir_.template_declaration(
            {ir_.value_template_parameter(token, ir_.strings.intern("N"))})};
    auto const output{CppRenderer{ir_}.render(
        in_namespace(ir_, "a", ir_.declaration(ir_.add_function(function))))};

    EXPECT_TRUE(output.contains("template <Token N>")) << output;
    EXPECT_TRUE(output.contains("use(Token Token, a::Token other) -> a::Token;")) << output;
}

TEST_F(AstTest, PreservesQualificationForAuthoredRecordNames) {
    auto const record{ir_.add_record(
        {.name = ir_.authored_fragment("Holder"),
         .children = {ir_.instance_member(ir_.types.named("a::Token", NameOrigin::global),
                                          ir_.strings.intern("value"))}})};

    EXPECT_NE(CppRenderer{ir_}.render(in_namespace(ir_, "a", record)).find("a::Token value;"),
              std::string::npos);
}

} // namespace
} // namespace lispb::cpp
