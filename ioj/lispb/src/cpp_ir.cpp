#include <lispb/cpp/cpp_ir.h>

#include <ioj/index_span.h>

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/enumerator_definition.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/expr_kind.h>
#include <lispb/cpp/function_kind.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_kind.h>
#include <lispb/cpp/range_storage.h>
#include <lispb/cpp/switches.h>
#include <lispb/cpp/template_kind.h>
#include <lispb/cpp/template_parameter_kind.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>

#include <cassert>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp {

namespace ir_detail {

auto node(NodeKind kind, std::size_t index) -> NodeId {
    assert(index <= NodeId::index_mask);
    return NodeId{(static_cast<std::uint32_t>(kind) << NodeId::kind_shift) |
                  static_cast<std::uint32_t>(index)};
}
}

namespace expr_detail {

auto handle(ExprKind kind, std::size_t index) -> Expr {
    assert(index <= Expr::index_mask);
    return Expr{(static_cast<std::uint32_t>(kind) << Expr::kind_shift) |
                static_cast<std::uint32_t>(index)};
}
}

/* **************************************** */
// Construction and storage
/* **************************************** */
auto CppIR::store_text(std::string_view value) -> StringId {
    return strings.intern(value);
}

auto CppIR::save_nodes(std::span<NodeId const> children) -> ioj::IndexSpan {
    return ir::save_range(children_, children);
}

auto CppIR::nodes(ioj::IndexSpan range) const -> std::span<NodeId const> {
    return ir::range_values(children_, range);
}

auto CppIR::save_exprs(std::span<Syntax const> values) -> ioj::IndexSpan {
    return ir::save_range(arguments_, values);
}

auto CppIR::exprs(ioj::IndexSpan range) const -> std::span<Syntax const> {
    return ir::range_values(arguments_, range);
}

auto CppIR::save_types(std::span<CppTypeId const> values) -> ioj::IndexSpan {
    return ir::save_range(type_references_, values);
}

auto CppIR::type_list(ioj::IndexSpan range) const -> std::span<CppTypeId const> {
    return ir::range_values(type_references_, range);
}

auto CppIR::save_dependencies(std::span<StringId const> values) -> ioj::IndexSpan {
    return ir::save_range(dependencies_, values);
}

auto CppIR::dependency_list(ioj::IndexSpan range) const -> std::span<StringId const> {
    return ir::range_values(dependencies_, range);
}

auto CppIR::blank_line() -> NodeId {
    return ir_detail::node(NodeKind::BlankLine, 0);
}

auto CppIR::line_comment(std::string_view text) -> NodeId {
    auto const index{line_comment_nodes_.text.size()};
    line_comment_nodes_.text.push_back(strings.intern(text));

    return ir_detail::node(NodeKind::LineComment, index);
}

auto CppIR::if_stmt(Expr condition,
                    ioj::IndexSpan then_block,
                    bool is_constexpr,
                    std::optional<ioj::IndexSpan> else_block) -> NodeId {
    auto const index{if_stmt_nodes_.condition.size()};
    if_stmt_nodes_.condition.push_back(condition);
    if_stmt_nodes_.then_children.push_back(then_block);
    if_stmt_nodes_.else_children.push_back(else_block);
    if_stmt_nodes_.is_constexpr.push_back(is_constexpr);

    return ir_detail::node(NodeKind::IfStmt, index);
}

auto CppIR::switch_stmt(Expr condition, std::span<SwitchCase const> cases) -> NodeId {
    auto& switches{switch_stmt_nodes_};
    ioj::IndexSpan const range{static_cast<std::uint32_t>(switches.case_labels.size()),
                               static_cast<std::uint32_t>(cases.size())};

    for (auto const& entry : cases) {
        auto const bit{switches.case_labels.size() % 8};
        if (bit == 0) {
            switches.case_braced.emplace_back();
        }

        if (entry.braced) {
            switches.case_braced.back() |= static_cast<ir::BracedX8>(1u << bit);
        }

        switches.case_labels.push_back(entry.label);
        switches.case_bodies.push_back(entry.body);
    }

    auto const index{switches.conditions.size()};
    switches.conditions.push_back(condition);
    switches.case_ranges.push_back(range);

    return ir_detail::node(NodeKind::SwitchStmt, index);
}

auto CppIR::expr_stmt(Expr expr) -> NodeId {
    auto const index{expr_stmt_nodes_.expr.size()};
    expr_stmt_nodes_.expr.push_back(expr);

    return ir_detail::node(NodeKind::ExprStmt, index);
}

auto CppIR::return_stmt(std::optional<Syntax> expr) -> NodeId {
    auto const index{return_stmt_nodes_.expr.size()};
    return_stmt_nodes_.expr.push_back(expr);

    return ir_detail::node(NodeKind::ReturnStmt, index);
}

auto CppIR::variable(CppTypeId type,
                     Syntax name,
                     std::optional<Syntax> initializer,
                     VariableOptions const options) -> NodeId {
    auto const index{variable_declaration_stmt_nodes_.type.size()};
    variable_declaration_stmt_nodes_.type.push_back(type);
    variable_declaration_stmt_nodes_.name.push_back(name);
    variable_declaration_stmt_nodes_.initializer.push_back(initializer);
    variable_declaration_stmt_nodes_.template_declaration.push_back(options.template_declaration);
    variable_declaration_stmt_nodes_.flags.push_back(options.flags);

    return ir_detail::node(NodeKind::VariableDeclarationStmt, index);
}

auto CppIR::variable(CppTypeId type, StringId name, std::optional<Syntax> initializer) -> NodeId {
    return variable(type, this->name(name), initializer);
}

auto CppIR::variable(CppTypeId type, std::string_view name, std::optional<Syntax> initializer)
    -> NodeId {
    return variable(type, strings.intern(name), initializer);
}

auto CppIR::variable(std::string_view type,
                     std::string_view name,
                     std::optional<Syntax> initializer) -> NodeId {
    return variable(types.intern(type), strings.intern(name), initializer);
}

auto CppIR::static_assertion(Expr condition) -> NodeId {
    auto const index{static_assert_nodes_.condition.size()};
    static_assert_nodes_.condition.push_back(condition);

    return ir_detail::node(NodeKind::StaticAssert, index);
}

auto CppIR::access(lispb::LanguageKeyword value) -> NodeId {
    auto const index{access_specifier_nodes_.access.size()};
    access_specifier_nodes_.access.push_back(value);

    return ir_detail::node(NodeKind::AccessSpecifier, index);
}

auto CppIR::include(StringId path, IncludeStyle style) -> NodeId {
    auto const index{include_nodes_.path.size()};
    include_nodes_.path.push_back(path);
    include_nodes_.style.push_back(style);

    return ir_detail::node(NodeKind::Include, index);
}

auto CppIR::assertion(Expr condition) -> NodeId {
    return macro_statement(name("assert", {"cassert"}), {parenthesized(condition)});
}

auto CppIR::include_dependencies() -> NodeId {
    return ir_detail::node(NodeKind::IncludeDependencies, 0);
}

auto CppIR::forward_declaration(Syntax name, TemplateId declaration) -> NodeId {
    auto const index{forward_declaration_nodes_.name.size()};
    forward_declaration_nodes_.name.push_back(name);
    forward_declaration_nodes_.template_declaration.push_back(declaration);

    return ir_detail::node(NodeKind::ForwardDeclaration, index);
}

auto CppIR::using_declaration(StringId name, CppTypeId type, TemplateId declaration) -> NodeId {
    auto const index{using_declaration_nodes_.name.size()};
    using_declaration_nodes_.name.push_back(name);
    using_declaration_nodes_.type.push_back(type);
    using_declaration_nodes_.template_declaration.push_back(declaration);

    return ir_detail::node(NodeKind::UsingDeclaration, index);
}

auto CppIR::using_declaration(std::string_view name, CppTypeId type, TemplateId declaration)
    -> NodeId {
    return using_declaration(strings.intern(name), type, declaration);
}

auto CppIR::using_import(CppTypeId qualified_name) -> NodeId {
    return using_declaration(StringId{}, types.reference(qualified_name));
}

auto CppIR::instance_member(CppTypeId type, StringId name, std::optional<Syntax> initializer)
    -> NodeId {
    auto const index{instance_members_.name.size()};
    instance_members_.type.push_back(type);
    instance_members_.name.push_back(name);
    instance_members_.initializer.push_back(initializer.value_or(Syntax{}));

    return ir_detail::node(NodeKind::InstanceMember, index);
}

auto CppIR::instance_member(CppTypeId type,
                            std::string_view name,
                            std::optional<Syntax> initializer) -> NodeId {
    return instance_member(type, strings.intern(name), initializer);
}

auto CppIR::constexpr_member(CppTypeId type, StringId name, Syntax initializer) -> NodeId {
    assert(initializer);

    auto const index{constexpr_members_.name.size()};
    constexpr_members_.type.push_back(type);
    constexpr_members_.name.push_back(name);
    constexpr_members_.initializer.push_back(initializer);

    return ir_detail::node(NodeKind::ConstexprMember, index);
}

auto CppIR::constexpr_member(CppTypeId type, std::string_view name, Syntax initializer) -> NodeId {
    return constexpr_member(type, strings.intern(name), initializer);
}

auto CppIR::enumeration(StringId name,
                        CppTypeId underlying_type,
                        std::span<EnumeratorDefinition const> values) -> NodeId {
    ioj::IndexSpan const range{static_cast<std::uint32_t>(enum_nodes_.enumerator_name.size()),
                               static_cast<std::uint32_t>(values.size())};
    for (auto const& value : values) {
        enum_nodes_.enumerator_name.push_back(value.name);
        enum_nodes_.enumerator_initializer.push_back(value.initializer);
    }

    auto const index{enum_nodes_.name.size()};
    enum_nodes_.name.push_back(name);
    enum_nodes_.underlying_type.push_back(underlying_type);
    enum_nodes_.values.push_back(range);

    return ir_detail::node(NodeKind::Enum, index);
}

auto CppIR::add_record(RecordDefinition const& definition) -> NodeId {
    auto const index{struct_nodes_.name.size()};
    struct_nodes_.name.push_back(definition.name);
    struct_nodes_.children.push_back(save_nodes(definition.children));
    struct_nodes_.bases.push_back(save_types(definition.bases));
    struct_nodes_.template_declaration.push_back(definition.template_declaration);
    struct_nodes_.dependencies.push_back(save_dependencies(definition.dependencies));

    return ir_detail::node(NodeKind::Struct, index);
}

auto CppIR::namespace_node(StringId name, std::span<NodeId const> children) -> NodeId {
    auto const index{namespace_nodes_.name.size()};
    namespace_nodes_.name.push_back(name);
    namespace_nodes_.children.push_back(save_nodes(children));

    return ir_detail::node(NodeKind::Namespace, index);
}

auto CppIR::namespace_node(std::string_view name, std::span<NodeId const> children) -> NodeId {
    return namespace_node(strings.intern(name), children);
}

auto CppIR::add_function(FunctionDefinition const& definition) -> NodeId {
    assert(definition.name);
    assert(definition.return_type != CppTypeId{} || definition.kind == FunctionKind::constructor ||
           definition.kind == FunctionKind::explicit_constructor);

    auto const index{functions_.name.size()};
    functions_.name.push_back(definition.name);
    functions_.return_type.push_back(definition.return_type);
    functions_.kind.push_back(definition.kind);

    auto const& implementation{definition.implementation};
    functions_.implementation.push_back(implementation.kind);
    functions_.body.push_back(save_nodes(implementation.body));

    auto const initializers{implementation.initializers};
    functions_.initializer_ranges.push_back({
        static_cast<std::uint32_t>(functions_.initializer_members.size()),
        static_cast<std::uint32_t>(initializers.size()),
    });

    for (auto const& initializer : initializers) {
        functions_.initializer_members.push_back(initializer.member);
        functions_.initializer_values.push_back(initializer.value);
    }

    functions_.exception_kind.push_back(definition.exception_kind);
    functions_.receiver.push_back(definition.receiver);
    functions_.flags.push_back(definition.flags);
    functions_.template_declaration.push_back(definition.template_declaration);

    functions_.parameters.push_back(
        ir::save_range(parameter_references_, std::span{definition.parameters}));

    return ir_detail::node(NodeKind::Function, index);
}

auto CppIR::get_view(FunctionId function) const -> FunctionView {
    auto const index{function.value};
    auto const initializers{functions_.initializer_ranges[index]};

    return {
        .name = functions_.name[index],
        .return_type = functions_.return_type[index],
        .kind = functions_.kind[index],
        .parameters = ir::range_values(parameter_references_, functions_.parameters[index]),
        .implementation = {
            .kind = functions_.implementation[index],
            .body = nodes(functions_.body[index]),
            .initializer_members = ir::range_values(functions_.initializer_members, initializers),
            .initializer_values = ir::range_values(functions_.initializer_values, initializers)},
        .exception_kind = functions_.exception_kind[index],
        .receiver = functions_.receiver[index],
        .flags = functions_.flags[index],
        .template_declaration = functions_.template_declaration[index],
    };
}

auto CppIR::get_view(FunctionParameterId parameter) const -> FunctionParameterView {
    auto const index{parameter.value};
    return {.type = parameters_.type[index], .name = parameters_.name[index]};
}

auto CppIR::parameter(CppTypeId type, StringId name) -> FunctionParameterId {
    FunctionParameterId const result{static_cast<std::uint32_t>(parameters_.name.size())};
    parameters_.type.push_back(type);
    parameters_.name.push_back(name);

    return result;
}

auto CppIR::parameter(CppTypeId type, std::string_view name) -> FunctionParameterId {
    return parameter(type, strings.intern(name));
}

auto CppIR::parameter(std::string_view type, std::string_view name) -> FunctionParameterId {
    return parameter(types.intern(type), strings.intern(name));
}

auto CppIR::raw(StringId value) -> NodeId {
    auto const index{raw_nodes_.text.size()};
    raw_nodes_.text.push_back(value);

    return ir_detail::node(NodeKind::Raw, index);
}

auto CppIR::raw_lines(std::span<StringId const> lines) -> NodeId {
    auto const index{raw_lines_nodes_.lines.size()};
    raw_lines_nodes_.lines.push_back(ir::save_range(raw_lines_, lines));

    return ir_detail::node(NodeKind::RawLines, index);
}

auto CppIR::name(std::string_view value, std::span<StringId const> dependencies) -> Syntax {
    return name(strings.intern(value), dependencies);
}

auto CppIR::name(std::string_view value, std::initializer_list<std::string_view> dependencies)
    -> Syntax {
    std::string const spelling{value};
    auto const ids{CppTypes::intern_dependencies(strings, dependencies)};
    return name(spelling, ids);
}

auto CppIR::name(StringId value, std::span<StringId const> dependencies) -> Syntax {
    assert(!strings.view(value).contains("::"));

    auto const index{static_cast<std::uint32_t>(named_exprs_.spelling.size())};
    named_exprs_.spelling.push_back(value);
    named_exprs_.dependencies.push_back(save_dependencies(dependencies));

    return {SyntaxKind::name, index};
}

auto CppIR::named(std::string_view value, std::span<StringId const> dependencies) -> Expr {
    return dependent_reference(name(value, dependencies));
}

auto CppIR::named(StringId value, std::span<StringId const> dependencies) -> Expr {
    return dependent_reference(name(value, dependencies));
}

auto CppIR::boolean_literal(bool const value) -> Expr {
    return finish_expression(expr_detail::handle(ExprKind::BooleanLiteral, value), types.std.bool_);
}

template <ir::NumericLiteralValue Value>
auto CppIR::numeric_literal(Value const number) -> Expr {
    if constexpr (std::floating_point<Value>) {
        if (!std::isfinite(number)) {
            auto const scalar{std::same_as<Value, float> ? types.std.f32 : types.std.f64};
            auto const limits{types.template_type(types.std.numeric_limits, {scalar})};
            auto const result{
                call(scope_name(limits, std::isnan(number) ? "quiet_NaN" : "infinity"))};
            return std::signbit(number) ? unary(UnaryOperator::Negate, result) : result;
        }

        if (std::signbit(number)) {
            return unary(UnaryOperator::Negate, literal(-number));
        }
    } else if constexpr (std::signed_integral<Value> && sizeof(Value) >= sizeof(std::int32_t)) {
        if (number == std::numeric_limits<Value>::min()) {
            return parenthesized(
                binary(BinaryOperator::Subtract,
                       unary(UnaryOperator::Negate, literal(std::numeric_limits<Value>::max())),
                       literal(1)));
        }

        if (number < 0) {
            return unary(UnaryOperator::Negate, literal(-number));
        }
    }

    auto const store = [this, number](auto& values, ExprKind const kind, CppTypeId const type) {
        auto const result{expr_detail::handle(kind, values.size())};
        values.push_back(number);

        return finish_expression(result, type);
    };

    if constexpr (std::same_as<Value, std::int8_t>) {
        return store(numeric_literal_exprs_.i8, ExprKind::I8Literal, types.std.i8);
    } else if constexpr (std::same_as<Value, std::int16_t>) {
        return store(numeric_literal_exprs_.i16, ExprKind::I16Literal, types.std.i16);
    } else if constexpr (std::same_as<Value, std::int32_t>) {
        return store(numeric_literal_exprs_.i32, ExprKind::I32Literal, types.std.i32);
    } else if constexpr (std::same_as<Value, std::int64_t>) {
        return store(numeric_literal_exprs_.i64, ExprKind::I64Literal, types.std.i64);
    } else if constexpr (std::same_as<Value, std::uint8_t>) {
        return store(numeric_literal_exprs_.u8, ExprKind::U8Literal, types.std.u8);
    } else if constexpr (std::same_as<Value, std::uint16_t>) {
        return store(numeric_literal_exprs_.u16, ExprKind::U16Literal, types.std.u16);
    } else if constexpr (std::same_as<Value, std::uint32_t>) {
        return store(numeric_literal_exprs_.u32, ExprKind::U32Literal, types.std.u32);
    } else if constexpr (std::same_as<Value, std::uint64_t>) {
        return store(numeric_literal_exprs_.u64, ExprKind::U64Literal, types.std.u64);
    } else if constexpr (std::same_as<Value, float>) {
        return store(numeric_literal_exprs_.f32, ExprKind::F32Literal, types.std.f32);
    } else if constexpr (std::same_as<Value, double>) {
        return store(numeric_literal_exprs_.f64, ExprKind::F64Literal, types.std.f64);
    }
}

template auto CppIR::numeric_literal(std::int8_t) -> Expr;
template auto CppIR::numeric_literal(std::int16_t) -> Expr;
template auto CppIR::numeric_literal(std::int32_t) -> Expr;
template auto CppIR::numeric_literal(std::int64_t) -> Expr;
template auto CppIR::numeric_literal(std::uint8_t) -> Expr;
template auto CppIR::numeric_literal(std::uint16_t) -> Expr;
template auto CppIR::numeric_literal(std::uint32_t) -> Expr;
template auto CppIR::numeric_literal(std::uint64_t) -> Expr;
template auto CppIR::numeric_literal(float) -> Expr;
template auto CppIR::numeric_literal(double) -> Expr;

auto CppIR::literal(CppTypeId type, std::string_view spelling) -> Expr {
    if (spelling.starts_with('-')) {
        return unary(UnaryOperator::Negate, literal(type, spelling.substr(1)));
    }

    auto const value{strings.intern(spelling)};
    auto const result{expr_detail::handle(ExprKind::Literal, literal_exprs_.spelling.size())};
    literal_exprs_.spelling.push_back(value);

    return finish_expression(result, type);
}

auto CppIR::string_literal(std::string_view value) -> Expr {
    return string_literal(strings.intern(value));
}

auto CppIR::string_literal(StringId value) -> Expr {
    auto const result{expr_detail::handle(ExprKind::StringLiteral, string_literal_exprs_.size())};
    string_literal_exprs_.push_back(value);

    return finish_expression(
        result,
        types.decorate(
            types.std.char_, "", std::format(" const[{}]", strings.view(value).size() + 1)));
}

auto CppIR::call(Syntax callee, std::span<Syntax const> arguments) -> Expr {
    auto const result{expr_detail::handle(ExprKind::Call, call_exprs_.callee.size())};
    call_exprs_.callee.push_back(callee);
    call_exprs_.arguments.push_back(save_exprs(arguments));

    return dependent_expression(result);
}

auto CppIR::member_access(Expr object, std::string_view member) -> Expr {
    return member_access(object, strings.intern(member));
}

auto CppIR::member_access(Expr object, StringId member) -> Expr {
    auto const result{expr_detail::handle(ExprKind::MemberAccess, member_exprs_.object.size())};
    member_exprs_.object.push_back(object);
    member_exprs_.member.push_back(member);

    return dependent_expression(result);
}

auto CppIR::scope_member(CppTypeId const owner, std::string_view const member) -> Expr {
    return scope_member(owner, strings.intern(member));
}

auto CppIR::scope_name(CppTypeId owner, std::string_view member) -> Syntax {
    return scope_name(owner, strings.intern(member));
}

auto CppIR::scope_name(CppTypeId owner, StringId member) -> Syntax {
    assert(owner != CppTypeId{});

    auto const index{static_cast<std::uint32_t>(scope_name_owners_.size())};
    scope_name_owners_.push_back(owner);
    scope_name_members_.push_back(member);

    return {SyntaxKind::scope_name, index};
}

auto CppIR::scope_member(CppTypeId const owner, StringId const member) -> Expr {
    return dependent_reference(scope_name(owner, member));
}

auto CppIR::unary(UnaryOperator operation, Expr operand) -> Expr {
    auto const result{expr_detail::handle(ExprKind::Unary, unary_exprs_.operation.size())};
    unary_exprs_.operation.push_back(operation);
    unary_exprs_.operand.push_back(operand);

    return dependent_expression(result);
}

auto CppIR::subscript(Expr object, Expr index) -> Expr {
    auto const result{expr_detail::handle(ExprKind::Subscript, subscript_exprs_.object.size())};
    subscript_exprs_.object.push_back(object);
    subscript_exprs_.index.push_back(index);

    return dependent_expression(result);
}

auto CppIR::binary(BinaryOperator operation, Expr left, Expr right) -> Expr {
    auto const result{expr_detail::handle(ExprKind::Binary, binary_exprs_.operation.size())};
    binary_exprs_.operation.push_back(operation);
    binary_exprs_.left.push_back(left);
    binary_exprs_.right.push_back(right);

    return dependent_expression(result);
}

auto CppIR::size_of(CppTypeId type) -> Expr {
    auto const result{expr_detail::handle(ExprKind::SizeOfType, size_of_types_.size())};
    size_of_types_.push_back(type);

    return finish_expression(result, types.std.size_t);
}

auto CppIR::size_of(Expr operand) -> Expr {
    auto const result{expr_detail::handle(ExprKind::SizeOfExpr, size_of_operands_.size())};
    size_of_operands_.push_back(operand);

    return finish_expression(result, types.std.size_t);
}

auto CppIR::align_of(CppTypeId type) -> Expr {
    auto const result{expr_detail::handle(ExprKind::AlignOfType, align_of_types_.size())};
    align_of_types_.push_back(type);

    return finish_expression(result, types.std.size_t);
}

auto CppIR::static_cast_expr(CppTypeId type, Expr operand) -> Expr {
    auto const result{expr_detail::handle(ExprKind::StaticCast, cast_exprs_.type.size())};
    cast_exprs_.type.push_back(type);
    cast_exprs_.operand.push_back(operand);

    return finish_expression(result, type);
}

auto CppIR::designated_initializer(StringId member, Expr value) -> Syntax {
    auto const index{static_cast<std::uint32_t>(designated_members_.size())};
    designated_members_.push_back(member);
    designated_values_.push_back(value);

    return {SyntaxKind::designated_initializer, index};
}

auto CppIR::init_list(std::span<Syntax const> elements) -> Syntax {
    auto const index{static_cast<std::uint32_t>(initializer_exprs_.type.size())};
    initializer_exprs_.type.push_back(std::nullopt);
    initializer_exprs_.elements.push_back(save_exprs(elements));

    return {SyntaxKind::initializer_list, index};
}

auto CppIR::init_list(std::span<Syntax const> elements, CppTypeId type) -> Expr {
    assert(type != CppTypeId{});

    auto const result{
        expr_detail::handle(ExprKind::InitializerList, initializer_exprs_.type.size())};
    initializer_exprs_.type.push_back(type);
    initializer_exprs_.elements.push_back(save_exprs(elements));
    // Preserve deduction when the written type is a template name such as std::array.
    return dependent_expression(result);
}

auto CppIR::type_reference(CppTypeId type) -> Syntax {
    assert(type != CppTypeId{});
    return {SyntaxKind::type_reference, type.value};
}

auto CppIR::decltype_type(Expr const operand) -> CppTypeId {
    std::vector<StringId> dependencies;
    collect_dependencies(operand, dependencies);

    return types.decltype_type(operand, dependencies);
}

auto CppIR::template_type(CppTypeId const primary, std::span<Syntax const> const arguments)
    -> CppTypeId {
    auto const expression{template_id(type_reference(primary), arguments)};
    std::vector<StringId> dependencies;
    collect_dependencies(expression, dependencies);

    return types.template_type(expression, dependencies);
}

auto CppIR::parenthesized(Expr expr) -> Expr {
    auto const result{
        expr_detail::handle(ExprKind::Parenthesized, parenthesized_exprs_.operand.size())};
    parenthesized_exprs_.operand.push_back(expr);

    return dependent_expression(result);
}

auto CppIR::template_id(Syntax callee, std::span<Syntax const> arguments) -> Syntax {
    auto const result{Syntax{SyntaxKind::template_id,
                             static_cast<std::uint32_t>(template_id_exprs_.callee.size())}};
    template_id_exprs_.callee.push_back(callee);
    template_id_exprs_.arguments.push_back(save_exprs(arguments));

    return result;
}

auto CppIR::type_template_parameter(StringId name) -> TemplateParameterId {
    auto const index{static_cast<std::uint32_t>(type_template_parameters_.name.size())};
    type_template_parameters_.name.push_back(name);

    return TemplateParameterId{(static_cast<std::uint32_t>(TemplateParameterKind::type) << 24) |
                               index};
}

auto CppIR::value_template_parameter(CppTypeId type, StringId name) -> TemplateParameterId {
    auto const index{static_cast<std::uint32_t>(value_template_parameters_.name.size())};
    value_template_parameters_.type.push_back(type);
    value_template_parameters_.name.push_back(name);

    return TemplateParameterId{(static_cast<std::uint32_t>(TemplateParameterKind::value) << 24) |
                               index};
}

auto CppIR::template_declaration(std::span<TemplateParameterId const> parameters) -> TemplateId {
    assert(!parameters.empty());

    auto const index{static_cast<std::uint32_t>(templates_.parameters.size())};
    templates_.parameters.push_back(ir::save_range(template_parameter_references_, parameters));

    return TemplateId{(static_cast<std::uint32_t>(TemplateKind::parameters) << 24) | index};
}

auto CppIR::template_specialization() -> TemplateId {
    return TemplateId{static_cast<std::uint32_t>(TemplateKind::explicit_specialization) << 24};
}

void CppIR::set_scope_bindings(NodeId node, std::span<StringId const> names) {
    scope_bindings_[node.value] = {names.begin(), names.end()};
}

/* **************************************** */
// Traversal and dependencies
/* **************************************** */
void CppIR::collect_dependencies(NodeId node, std::vector<StringId>& result) const {
    auto append = [&](std::span<StringId const> values) {
        result.insert(result.end(), values.begin(), values.end());
    };

    auto type = [&](CppTypeId id) { append(types.dependencies(id)); };
    auto const i{node.index()};

    switch (node.kind()) {
        case NodeKind::StaticAssert:
            collect_dependencies(static_assert_nodes_.condition[i], result);
            break;
        case NodeKind::ExprStmt:
            collect_dependencies(expr_stmt_nodes_.expr[i], result);
            break;
        case NodeKind::DeclarationMacro:
            collect_dependencies(declaration_macros_[i], result);
            break;
        case NodeKind::ReturnStmt:
            if (auto const value{return_stmt_nodes_.expr[i]}) {
                collect_dependencies(*value, result);
            }
            break;
        case NodeKind::VariableDeclarationStmt:
            collect_dependencies(variable_declaration_stmt_nodes_.template_declaration[i], result);
            type(variable_declaration_stmt_nodes_.type[i]);
            collect_dependencies(variable_declaration_stmt_nodes_.name[i], result);
            if (auto const initializer{variable_declaration_stmt_nodes_.initializer[i]}) {
                collect_dependencies(*initializer, result);
            }
            break;
        case NodeKind::IfStmt:
            collect_dependencies(if_stmt_nodes_.condition[i], result);
            break;
        case NodeKind::SwitchStmt: {
            auto const& switches{switch_stmt_nodes_};
            collect_dependencies(switches.conditions[i], result);
            auto const range{switches.case_ranges[i]};

            for (auto const label : ir::range_values(switches.case_labels, range)) {
                if (label) {
                    collect_dependencies(label, result);
                }
            }
            break;
        }
        case NodeKind::ForwardDeclaration:
            collect_dependencies(forward_declaration_nodes_.name[i], result);
            collect_dependencies(forward_declaration_nodes_.template_declaration[i], result);
            break;
        case NodeKind::UsingDeclaration:
            collect_dependencies(using_declaration_nodes_.template_declaration[i], result);
            type(using_declaration_nodes_.type[i]);
            break;
        case NodeKind::InstanceMember:
            type(instance_members_.type[i]);
            if (auto const value{instance_members_.initializer[i]}) {
                collect_dependencies(value, result);
            }
            break;
        case NodeKind::ConstexprMember:
            type(constexpr_members_.type[i]);
            collect_dependencies(constexpr_members_.initializer[i], result);
            break;
        case NodeKind::Function: {
            collect_dependencies(functions_.name[i], result);
            collect_dependencies(functions_.template_declaration[i], result);

            if (functions_.return_type[i] != CppTypeId{}) {
                type(functions_.return_type[i]);
            }

            auto const range{functions_.parameters[i]};

            for (auto const parameter : ir::range_values(parameter_references_, range)) {
                type(parameters_.type[parameter.value]);
            }

            auto const initializers{functions_.initializer_ranges[i]};

            for (auto const value : ir::range_values(functions_.initializer_values, initializers)) {
                collect_dependencies(value, result);
            }
            break;
        }
        case NodeKind::Enum:
            if (enum_nodes_.underlying_type[i] != CppTypeId{}) {
                type(enum_nodes_.underlying_type[i]);
            }

            for (auto const initializer :
                 ir::range_values(enum_nodes_.enumerator_initializer, enum_nodes_.values[i])) {
                if (initializer) {
                    collect_dependencies(initializer, result);
                }
            }
            break;
        case NodeKind::Struct:
            collect_dependencies(struct_nodes_.name[i], result);
            collect_dependencies(struct_nodes_.template_declaration[i], result);
            append(dependency_list(struct_nodes_.dependencies[i]));

            for (auto const base : type_list(struct_nodes_.bases[i])) {
                type(base);
            }
            break;
        default:
            break;
    }

    for_each_child(node, [&](NodeId child) { collect_dependencies(child, result); });
}

void CppIR::collect_dependencies(Expr expr, std::vector<StringId>& result) const {
    auto const index{expr.index()};
    auto append = [&](std::span<StringId const> values) {
        result.insert(result.end(), values.begin(), values.end());
    };

    switch (expr.kind()) {
        case ExprKind::Parenthesized:
            collect_dependencies(parenthesized_exprs_.operand[index], result);
            break;
        case ExprKind::Call:
            collect_dependencies(call_exprs_.callee[index], result);

            for (auto const child : exprs(call_exprs_.arguments[index])) {
                collect_dependencies(child, result);
            }
            break;
        case ExprKind::MemberAccess:
            collect_dependencies(member_exprs_.object[index], result);
            break;
        case ExprKind::Subscript:
            collect_dependencies(subscript_exprs_.object[index], result);
            collect_dependencies(subscript_exprs_.index[index], result);
            break;
        case ExprKind::Binary:
            collect_dependencies(binary_exprs_.left[index], result);
            collect_dependencies(binary_exprs_.right[index], result);
            break;
        case ExprKind::Unary:
            collect_dependencies(unary_exprs_.operand[index], result);
            break;
        case ExprKind::SizeOfType:
            append(types.dependencies(size_of_types_[index]));
            break;
        case ExprKind::SizeOfExpr:
            collect_dependencies(size_of_operands_[index], result);
            break;
        case ExprKind::AlignOfType:
            append(types.dependencies(align_of_types_[index]));
            break;
        case ExprKind::StaticCast:
            append(types.dependencies(cast_exprs_.type[index]));
            collect_dependencies(cast_exprs_.operand[index], result);
            break;
        case ExprKind::InitializerList:
            if (auto const type{initializer_exprs_.type[index]}) {
                append(types.dependencies(*type));
            }

            for (auto const child : exprs(initializer_exprs_.elements[index])) {
                collect_dependencies(child, result);
            }
            break;
        case ExprKind::I8Literal:
        case ExprKind::I16Literal:
        case ExprKind::U8Literal:
        case ExprKind::U16Literal:
            append(types.dependencies(expression_type(expr)));
            break;
        case ExprKind::Literal:
        case ExprKind::BooleanLiteral:
        case ExprKind::I32Literal:
        case ExprKind::I64Literal:
        case ExprKind::U32Literal:
        case ExprKind::U64Literal:
        case ExprKind::F32Literal:
        case ExprKind::F64Literal:
        case ExprKind::StringLiteral:
            break;
        case ExprKind::SymbolReference:
            collect_dependencies(symbol_references_[index], result);
            break;
        case ExprKind::Invalid:
            std::unreachable();
    }
}

void CppIR::collect_dependencies(TemplateId declaration, std::vector<StringId>& result) const {
    if (!declaration) {
        return;
    }

    if (declaration.kind() != TemplateKind::parameters) {
        return;
    }

    auto const range{templates_.parameters[declaration.index()]};

    for (auto const parameter : ir::range_values(template_parameter_references_, range)) {
        if (parameter.kind() == TemplateParameterKind::value) {
            result.append_range(
                types.dependencies(value_template_parameters_.type[parameter.index()]));
        }
    }
}

auto CppIR::expression_type(Expr expression) const -> CppTypeId {
    assert(expression);

    auto const& types_for_kind{expression_types_[expression.kind()]};
    assert(expression.index() < types_for_kind.size());

    auto const type{types_for_kind[expression.index()]};
    assert(type != CppTypeId{});

    return type;
}

auto CppIR::finish_expression(Expr expression, CppTypeId type) -> Expr {
    assert(type != CppTypeId{});

    auto& types_for_kind{expression_types_[expression.kind()]};
    if (types_for_kind.size() <= expression.index()) {
        types_for_kind.resize(expression.index() + 1);
    }

    types_for_kind[expression.index()] = type;
    return expression;
}

auto CppIR::dependent_expression(Expr expression) -> Expr {
    std::vector<StringId> dependencies;
    collect_dependencies(expression, dependencies);

    return finish_expression(expression, types.decltype_type(expression, dependencies));
}

auto CppIR::reference(Syntax symbol, CppTypeId type) -> Expr {
    assert(symbol.kind() == SyntaxKind::name || symbol.kind() == SyntaxKind::scope_name ||
           symbol.kind() == SyntaxKind::member_name ||
           symbol.kind() == SyntaxKind::type_reference || symbol.kind() == SyntaxKind::template_id);
    auto const result{expr_detail::handle(ExprKind::SymbolReference, symbol_references_.size())};
    symbol_references_.push_back(symbol);

    return finish_expression(result, type);
}

auto CppIR::dependent_reference(Syntax symbol) -> Expr {
    std::vector<StringId> dependencies;
    collect_dependencies(symbol, dependencies);

    return reference(symbol, types.decltype_type(symbol, dependencies));
}

auto CppIR::member_name(Expr object, std::string_view member) -> Syntax {
    return member_name(object, strings.intern(member));
}

auto CppIR::member_name(Expr object, StringId member) -> Syntax {
    auto const index{static_cast<std::uint32_t>(member_exprs_.object.size())};
    member_exprs_.object.push_back(object);
    member_exprs_.member.push_back(member);

    return {SyntaxKind::member_name, index};
}

void CppIR::collect_dependencies(Syntax syntax, std::vector<StringId>& result) const {
    auto const index{syntax.index()};
    auto append = [&](std::span<StringId const> dependencies) {
        result.insert(result.end(), dependencies.begin(), dependencies.end());
    };

    switch (syntax.kind()) {
        case SyntaxKind::expression:
            collect_dependencies(syntax.expression(), result);
            break;
        case SyntaxKind::name:
            append(dependency_list(named_exprs_.dependencies[index]));
            break;
        case SyntaxKind::type_reference:
            append(types.dependencies(CppTypeId{index}));
            break;
        case SyntaxKind::macro_invocation:
            collect_dependencies(call_exprs_.callee[index], result);

            for (auto argument : exprs(call_exprs_.arguments[index])) {
                collect_dependencies(argument, result);
            }
            break;
        case SyntaxKind::template_id:
            collect_dependencies(template_id_exprs_.callee[index], result);

            for (auto argument : exprs(template_id_exprs_.arguments[index])) {
                collect_dependencies(argument, result);
            }
            break;
        case SyntaxKind::member_name:
            collect_dependencies(member_exprs_.object[index], result);
            break;
        case SyntaxKind::scope_name:
            append(types.dependencies(scope_name_owners_[index]));
            break;
        case SyntaxKind::initializer_list:
            for (auto element : exprs(initializer_exprs_.elements[index])) {
                collect_dependencies(element, result);
            }
            break;
        case SyntaxKind::designated_initializer:
            collect_dependencies(designated_values_[index], result);
            break;
        case SyntaxKind::invalid:
            std::unreachable();
    }
}

auto CppIR::macro_invocation(Syntax name, std::span<Syntax const> arguments) -> Syntax {
    auto const index{static_cast<std::uint32_t>(call_exprs_.callee.size())};
    call_exprs_.callee.push_back(name);
    call_exprs_.arguments.push_back(save_exprs(arguments));

    return {SyntaxKind::macro_invocation, index};
}

auto CppIR::macro_statement(Syntax name, std::span<Syntax const> arguments) -> NodeId {
    auto const index{declaration_macros_.size()};
    declaration_macros_.push_back(macro_invocation(name, arguments));

    return ir_detail::node(NodeKind::DeclarationMacro, index);
}

} // namespace lispb::cpp
