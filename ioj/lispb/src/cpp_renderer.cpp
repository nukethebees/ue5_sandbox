#include <lispb/cpp/cpp_renderer.h>

#include <ioj/index_span.h>
#include <ioj/is_any.h>

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/environment_guard.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/expr_kind.h>
#include <lispb/cpp/function_exception_kind.h>
#include <lispb/cpp/function_implementation_kind.h>
#include <lispb/cpp/function_kind.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/include.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_kind.h>
#include <lispb/cpp/range_storage.h>
#include <lispb/cpp/template_kind.h>
#include <lispb/cpp/template_parameter_kind.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/cpp_string.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp {

namespace environment_detail {

auto components(Strings& strings, std::string const& name) -> std::vector<StringId> {
    // Borrow an owned spelling because interning can move the Strings buffer.
    std::vector<StringId> result;
    std::string_view remaining{name};
    if (remaining.starts_with("::")) {
        remaining.remove_prefix(2);
    }

    while (!remaining.empty()) {
        auto const end{remaining.find("::")};
        result.push_back(strings.intern(remaining.substr(0, end)));
        if (end == std::string_view::npos) {
            break;
        }

        remaining.remove_prefix(end + 2);
    }

    return result;
}

}

namespace expr_detail {
template <std::floating_point Value>
void append_floating_literal(std::string& output, Value const value) {
    auto spelling{std::format("{}", value)};
    if (spelling.find_first_of(".eE") == std::string::npos) {
        spelling += ".0";
    }

    output += spelling;
    if constexpr (std::same_as<Value, float>) {
        output += 'f';
    }
}

auto binary_precedence(BinaryOperator operation) -> int {
    switch (operation) {
        case BinaryOperator::Assign:
        case BinaryOperator::AddAssign:
        case BinaryOperator::SubtractAssign:
        case BinaryOperator::MultiplyAssign:
        case BinaryOperator::DivideAssign:
        case BinaryOperator::ModuloAssign:
            return 1;
        case BinaryOperator::LogicalOr:
            return 2;
        case BinaryOperator::LogicalAnd:
            return 3;
        case BinaryOperator::BitwiseOr:
            return 4;
        case BinaryOperator::Equal:
        case BinaryOperator::NotEqual:
            return 5;
        case BinaryOperator::Greater:
        case BinaryOperator::GreaterEqual:
        case BinaryOperator::Less:
        case BinaryOperator::LessEqual:
            return 6;
        case BinaryOperator::ThreeWay:
            return 7;
        case BinaryOperator::Add:
        case BinaryOperator::Subtract:
            return 9;
        case BinaryOperator::Multiply:
        case BinaryOperator::Divide:
        case BinaryOperator::Modulo:
            return 10;
    }

    std::unreachable();
}

auto is_postfix(UnaryOperator operation) -> bool {
    return operation == UnaryOperator::PostfixIncrement ||
           operation == UnaryOperator::PostfixDecrement;
}
}

/* **************************************** */
// Entry points
/* **************************************** */
CppRenderer::CppRenderer(CppIR const& ir, Diagnostics& diagnostics)
    : ir_{ir}
    , diagnostics_{diagnostics} {}

auto CppRenderer::render(CppFileDefinition const& file) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    state_.clear();
    auto const& file_nodes{file.nodes};
    std::vector<StringId> dependencies;

    for (auto const node : file_nodes) {
        ir_.collect_dependencies(node, dependencies);
    }

    std::vector<std::string_view> paths;

    for (auto const dependency : dependencies) {
        auto const header{ir_.strings.view(dependency)};
        auto const place{std::ranges::lower_bound(paths, header)};
        if (place == paths.end() || *place != header) {
            paths.insert(place, header);
        }
    }

    std::vector<std::vector<std::string>> include_groups;
    std::vector<std::string> quoted;
    std::vector<std::string> system;

    for (auto const path : paths) {
        (include_is_system(path) ? system : quoted).emplace_back(path);
    }

    if (!quoted.empty()) {
        include_groups.push_back(std::move(quoted));
    }

    if (!system.empty()) {
        include_groups.push_back(std::move(system));
    }

    RETURN_IF_ERROR(initialize_environments(file_nodes));

    RenderContext const ctx{.include_groups = include_groups};
    std::string output{"// This file is autogenerated. Do not edit by hand.\n"
                       "// Edit lispb/schema and regenerate it instead.\n\n"
                       "#pragma once"};

    if (!file_nodes.empty()) {
        output += "\n\n";
        RETURN_IF_ERROR(append_nodes(output, file_nodes, ctx));
    }

    while (!output.empty() && output.back() == '\n') {
        output.pop_back();
    }

    output += '\n';

    return ok<Result>(std::move(output));
}

/* **************************************** */
// Types
auto CppRenderer::in_record_scope(EnvironmentId environment) const -> bool {
    while (state_.environments.kind(environment) == EnvironmentKind::template_) {
        environment = state_.environments.parent(environment);
    }

    return state_.environments.kind(environment) == EnvironmentKind::record;
}

/* **************************************** */
// Types and environments
/* **************************************** */
auto CppRenderer::append_type(std::string& output, CppTypeId const type, RenderContext const& ctx)
    -> DiagnosticId {
    using Result = DiagnosticId;

    assert(type.value < ir_.types.shapes_.size());

    auto const shape{ir_.types.shapes_[type.value]};

    if (shape.form == CppTypeForm::raw) {
        output += ir_.types.spelling(type);
    } else if (shape.form == CppTypeForm::named) {
        std::vector<StringId> components;

        for (auto const component :
             std::span{ir_.types.name_components_}.subspan(shape.parts.offset, shape.parts.count)) {
            components.push_back(component);
        }

        RETURN_IF_ERROR(append_name(output, components, shape.origin));

    } else if (shape.form == CppTypeForm::decltype_) {
        output += "decltype(";
        RETURN_IF_ERROR(append_expr(output, shape.operand, ctx));

        output += ')';
    } else if (shape.form == CppTypeForm::template_id) {
        RETURN_IF_ERROR(append_expr(output, shape.operand, ctx));

    } else if (shape.form == CppTypeForm::nested) {
        RETURN_IF_ERROR(append_type(output, shape.owner, ctx));

        output += "::";
        output += ir_.strings.view(shape.member);
    } else {
        for (auto const part :
             std::span{ir_.types.parts_}.subspan(shape.parts.offset, shape.parts.count)) {
            if (part.type != CppTypeId{}) {
                RETURN_IF_ERROR(append_type(output, part.type, ctx));

            } else {
                output += ir_.strings.view(part.text);
            }
        }
    }

    return {};
}

auto CppRenderer::alias_scope(SymbolBinding alias) -> ErrorOr<EnvironmentId> {
    using Result = ErrorOr<EnvironmentId>;

    auto const shape{ir_.types.shapes_[alias.aliased_type.value]};
    if (shape.form != CppTypeForm::named) {
        return ok<Result>(EnvironmentId{});
    }

    auto const components{
        std::span{ir_.types.name_components_}.subspan(shape.parts.offset, shape.parts.count)};
    auto resolved_result{resolve_name(components, shape.origin, alias.declaring_scope)};
    RETURN_IF_ERROR(resolved_result);
    auto const resolved{*resolved_result};
    if (resolved.prefix_size != components.size()) {
        return ok<Result>(EnvironmentId{});
    }

    if (resolved.symbol.aliased_type != CppTypeId{}) {
        return alias_scope(resolved.symbol);
    }

    return ok<Result>(resolved.symbol.introduced_scope);
}

auto CppRenderer::resolve_name(std::span<StringId const> components,
                               NameOrigin origin,
                               EnvironmentId environment) -> ErrorOr<ResolvedName> {
    using Result = ErrorOr<ResolvedName>;

    auto& environments{state_.environments};
    auto const start{origin == NameOrigin::global ? environments.global() : environment};
    auto const first{environments.lookup(start, components.first(1))};
    if (first.status != LookupStatus::found) {
        if (origin == NameOrigin::global) {
            auto reference_result{environments.reference(diagnostics_, start, components)};
            RETURN_IF_ERROR(reference_result);

            return ok<Result>(ResolvedName{*reference_result, components.size()});
        }

        return ok<Result>(ResolvedName{});
    }

    ResolvedName result{first.symbol, 1};
    auto const count{components.size()};

    while (result.prefix_size < count) {
        auto scope{result.symbol.introduced_scope};
        if (result.symbol.aliased_type != CppTypeId{}) {
            ASSIGN_OR_RETURN(scope, alias_scope(result.symbol));
        }

        if (scope.is_null()) {
            return ok<Result>(result);
        }

        auto const next{environments.lookup_local(scope, components[result.prefix_size])};
        if (next.status != LookupStatus::found) {
            if (origin == NameOrigin::global) {
                auto reference_result2{environments.reference(
                    diagnostics_, scope, components.subspan(result.prefix_size))};
                RETURN_IF_ERROR(reference_result2);

                return ok<Result>(ResolvedName{*reference_result2, count});
            }

            return ok<Result>(result);
        }

        result.symbol = next.symbol;
        ++result.prefix_size;
    }

    return ok<Result>(result);
}

auto CppRenderer::append_name(std::string& output,
                              std::span<StringId const> components,
                              NameOrigin origin) -> DiagnosticId {
    using Result = DiagnosticId;

    std::string canonical;

    for (auto const component : components) {
        if (!canonical.empty()) {
            canonical += "::";
        }

        canonical += ir_.strings.view(component);
    }

    auto target_result{resolve_name(components, origin, state_.current)};
    RETURN_IF_ERROR(target_result);
    auto const target{*target_result};
    if (target.prefix_size == 0) {
        output += canonical;

        return {};
    }

    auto const count{components.size()};

    for (auto first{target.prefix_size - 1};; --first) {
        auto const candidate{components.subspan(first, target.prefix_size - first)};
        auto result_result{resolve_name(candidate, NameOrigin::enclosing, state_.current)};
        RETURN_IF_ERROR(result_result);
        auto const result{*result_result};
        if (result.prefix_size == candidate.size() &&
            result.symbol.same_declaration(target.symbol)) {
            for (auto component{first}; component < count; ++component) {
                if (component != first) {
                    output += "::";
                }

                output += ir_.strings.view(components[component]);
            }

            return {};
        }

        if (first == 0) {
            // Preserve authored qualification when the complete name cannot be checked.
            if (origin == NameOrigin::global &&
                state_.environments.lookup(state_.current, components.first(1)).status !=
                    LookupStatus::unknown) {
                output += "::";
            }

            output += canonical;
            return {};
        }
    }
}

/* **************************************** */
// Environments, expressions and nodes
auto CppRenderer::declaration_name(Syntax syntax) -> StringId {
    while (syntax.kind() == SyntaxKind::template_id) {
        syntax = ir_.template_id_exprs_.callee[syntax.index()];
    }

    if (syntax.kind() != SyntaxKind::name) {
        return {};
    }

    auto const text{ir_.strings.view(ir_.named_exprs_.spelling[syntax.index()])};
    return ir_.strings.intern(text.substr(0, text.find_first_of("<:")));
}

void CppRenderer::declare_name(EnvironmentId environment,
                               Syntax syntax,
                               CppDeclarationId declaration) {
    auto& environments{state_.environments};
    auto const name{declaration_name(syntax)};
    if (name.value != 0) {
        environments.declare(environment, name, declaration);
    } else {
        environments.mark_unknown(environment);
    }
}

auto CppRenderer::collect_environment(EnvironmentId environment,
                                      std::span<NodeId const> children,
                                      bool bindings_known) -> DiagnosticId {
    using Result = DiagnosticId;

    auto& state{state_};
    auto& environments{state.environments};

    for (auto const node : children) {
        auto const i{node.index()};
        auto add_name = [&](auto name, CppDeclarationId declaration) {
            std::string const text{ir_.strings.view(name)};
            if (!text.empty()) {
                environments.declare(environment,
                                     ir_.strings.intern(text.substr(0, text.find_first_of("<:"))),
                                     declaration);
            }
        };

        auto const declaration{CppDeclarationId{node}};
        auto const bindings{ir_.scope_bindings_.find(node.value)};
        auto const has_bindings{bindings != ir_.scope_bindings_.end()};

        switch (node.kind()) {
            case NodeKind::Namespace: {
                std::string const name{ir_.strings.view(ir_.namespace_nodes_.name[i])};
                auto nested{environment};
                for (auto const component : environment_detail::components(ir_.strings, name)) {
                    ASSIGN_OR_RETURN(
                        nested,
                        environments.named(
                            diagnostics_, nested, EnvironmentKind::namespace_, component));
                }

                state.node_environments[RenderState::node_key(node, environment)] = nested;
                RETURN_IF_ERROR(
                    collect_environment(nested, ir_.nodes(ir_.namespace_nodes_.children[i])));
                break;
            }
            case NodeKind::Struct: {
                auto const name{declaration_name(ir_.struct_nodes_.name[i])};
                auto nested{EnvironmentId{}};
                if (name.value == 0) {
                    environments.mark_unknown(environment);
                    ASSIGN_OR_RETURN(
                        nested,
                        environments.append(diagnostics_, environment, EnvironmentKind::record));
                    environments.mark_unknown(nested);
                } else {
                    ASSIGN_OR_RETURN(
                        nested,
                        environments.named(
                            diagnostics_, environment, EnvironmentKind::record, name, declaration));
                    auto const symbol{environments.declare(environment, name, declaration, nested)};
                    environments.bind(nested, name, symbol);
                }

                state.node_environments[RenderState::node_key(node, environment)] = nested;
                collect_template_parameters(nested, ir_.struct_nodes_.template_declaration[i]);
                RETURN_IF_ERROR(collect_environment(
                    nested, ir_.nodes(ir_.struct_nodes_.children[i]), has_bindings));

                if (!has_bindings && ir_.struct_nodes_.bases[i].count != 0) {
                    environments.mark_unknown(nested);
                }

                if (has_bindings) {
                    for (auto const binding : bindings->second) {
                        environments.declare(nested, binding, declaration);
                    }
                }
                break;
            }
            case NodeKind::Enum: {
                auto const name{ir_.enum_nodes_.name[i]};
                auto nested_result{environments.named(
                    diagnostics_, environment, EnvironmentKind::record, name, declaration)};
                RETURN_IF_ERROR(nested_result);
                auto const nested{*nested_result};
                auto const range{ir_.enum_nodes_.values[i]};

                for (auto const enumerator :
                     ir::range_values(ir_.enum_nodes_.enumerator_name, range)) {
                    environments.declare(nested, enumerator, declaration);
                }
                break;
            }
            case NodeKind::ForwardDeclaration:
                declare_name(environment, ir_.forward_declaration_nodes_.name[i], declaration);
                break;
            case NodeKind::UsingDeclaration:
                if (ir_.using_declaration_nodes_.name[i].value != 0) {
                    environments.declare(environment,
                                         ir_.using_declaration_nodes_.name[i],
                                         declaration,
                                         {},
                                         ir_.using_declaration_nodes_.type[i]);
                } else {
                    auto const type{ir_.using_declaration_nodes_.type[i]};
                    auto const shape{ir_.types.shapes_[type.value]};
                    assert(shape.form == CppTypeForm::named && shape.parts.count > 1);

                    auto const components{std::span{ir_.types.name_components_}.subspan(
                        shape.parts.offset, shape.parts.count)};
                    auto resolve_name_result{resolve_name(
                        components.first(components.size() - 1), shape.origin, environment)};
                    RETURN_IF_ERROR(resolve_name_result);
                    auto const qualifier{*resolve_name_result};
                    auto const inherited_constructor{
                        qualifier.prefix_size == components.size() - 1 &&
                        qualifier.symbol.aliased_type != CppTypeId{} &&
                        components.back() == components[components.size() - 2]};
                    if (!inherited_constructor) {
                        auto target_result{resolve_name(components, shape.origin, environment)};
                        RETURN_IF_ERROR(target_result);
                        auto const target{*target_result};
                        if (target.prefix_size == components.size()) {
                            environments.bind(environment, components.back(), target.symbol);
                        } else {
                            add_name(components.back(), declaration);
                        }
                    }
                }
                break;
            case NodeKind::InstanceMember:
                add_name(ir_.instance_members_.name[i], declaration);
                break;
            case NodeKind::ConstexprMember:
                add_name(ir_.constexpr_members_.name[i], declaration);
                break;
            case NodeKind::VariableDeclarationStmt:
                if (ir_.variable_declaration_stmt_nodes_.template_declaration[i]) {
                    declare_name(
                        environment, ir_.variable_declaration_stmt_nodes_.name[i], declaration);
                }
                break;
            case NodeKind::Function:
                declare_name(
                    environment, ir_.get_view(FunctionId{i}).name, CppDeclarationId{FunctionId{i}});
                break;
            case NodeKind::Raw:
            case NodeKind::RawLines:
                if (!bindings_known && !has_bindings) {
                    auto const text{node.kind() == NodeKind::Raw
                                        ? ir_.strings.view(ir_.raw_nodes_.text[i])
                                        : std::string_view{}};
                    if ((!text.empty() && !text.starts_with("#include ")) ||
                        node.kind() == NodeKind::RawLines) {
                        environments.mark_unknown(environment);
                    }
                }
                break;
            default:
                break;
        }

        if (node.kind() != NodeKind::Struct && has_bindings) {
            for (auto const name : bindings->second) {
                add_name(name, declaration);
            }
        }
    }

    return {};
}

void CppRenderer::collect_template_parameters(EnvironmentId environment, TemplateId declaration) {
    auto& state{state_};
    if (!declaration || declaration.kind() == TemplateKind::explicit_specialization) {
        return;
    }

    auto const range{ir_.templates_.parameters[declaration.index()]};

    for (auto const parameter : ir::range_values(ir_.template_parameter_references_, range)) {
        auto const name{parameter.kind() == TemplateParameterKind::type
                            ? ir_.type_template_parameters_.name[parameter.index()]
                            : ir_.value_template_parameters_.name[parameter.index()]};
        if (name.value != 0) {
            state.environments.declare(environment, name, CppDeclarationId{parameter});
        }
    }
}

auto CppRenderer::block_environment(std::span<NodeId const> children, EnvironmentKind kind)
    -> ErrorOr<EnvironmentId> {
    using Result = ErrorOr<EnvironmentId>;

    auto& state{state_};
    auto environment_result{state.environments.append(diagnostics_, state.current, kind)};
    RETURN_IF_ERROR(environment_result);
    auto const environment{*environment_result};
    RETURN_IF_ERROR(collect_environment(environment, children));

    return ok<Result>(environment);
}

auto CppRenderer::initialize_environments(std::span<NodeId const> children) -> DiagnosticId {
    auto& state{state_};
    return collect_environment(state.environments.global(), children);
}

auto CppRenderer::type_symbol(CppTypeId type, EnvironmentId environment) -> ErrorOr<SymbolBinding> {
    using Result = ErrorOr<SymbolBinding>;

    type = ir_.types.unqualified_type(type);
    if (type == CppTypeId{}) {
        return ok<Result>(SymbolBinding{});
    }

    auto const shape{ir_.types.shapes_[type.value]};
    if (shape.form == CppTypeForm::named) {
        auto const components{
            std::span{ir_.types.name_components_}.subspan(shape.parts.offset, shape.parts.count)};
        auto resolved_result{resolve_name(components, shape.origin, environment)};
        RETURN_IF_ERROR(resolved_result);
        auto const resolved{*resolved_result};
        if (resolved.prefix_size == components.size()) {
            return ok<Result>(resolved.symbol);
        }
    } else if (shape.form == CppTypeForm::raw) {
        auto const name{ir_.types.spelling_id(type)};
        auto const found{state_.environments.lookup(environment, std::span{&name, 1})};
        if (found.status == LookupStatus::found) {
            return ok<Result>(found.symbol);
        }
    }

    return ok<Result>(SymbolBinding{});
}

auto CppRenderer::value_symbol(Syntax value) -> ErrorOr<SymbolBinding> {
    using Result = ErrorOr<SymbolBinding>;

    if (value.kind() == SyntaxKind::expression) {
        auto const expression{value.expression()};
        if (expression.kind() == ExprKind::SymbolReference) {
            return value_symbol(ir_.symbol_references_[expression.index()]);
        }
    } else if (value.kind() == SyntaxKind::name) {
        auto const name{ir_.named_exprs_.spelling[value.index()]};
        auto const found{state_.environments.lookup(state_.current, std::span{&name, 1})};
        if (found.status == LookupStatus::found) {
            return ok<Result>(found.symbol);
        }
    } else if (value.kind() == SyntaxKind::scope_name) {
        auto type_symbol_result{type_symbol(ir_.scope_name_owners_[value.index()], state_.current)};
        RETURN_IF_ERROR(type_symbol_result);
        auto const owner{*type_symbol_result};
        auto scope{owner.introduced_scope};

        if (owner.aliased_type != CppTypeId{}) {
            ASSIGN_OR_RETURN(scope, alias_scope(owner));
        }

        if (!scope.is_null()) {
            auto const found{
                state_.environments.lookup_local(scope, ir_.scope_name_members_[value.index()])};
            if (found.status == LookupStatus::found) {
                return ok<Result>(found.symbol);
            }
        }
    }

    return ok<Result>(SymbolBinding{});
}

auto CppRenderer::declaration_destination(SymbolBinding symbol) -> ErrorOr<TypeDestination> {

    CppTypeId type{};
    if (symbol.declaration.kind() == CppDeclarationKind::parameter) {
        type = ir_.get_view(FunctionParameterId{symbol.declaration.index()}).type;
    } else if (auto const node{symbol.declaration.node()}) {
        auto const index{node->index()};

        switch (node->kind()) {
            case NodeKind::VariableDeclarationStmt:
                type = ir_.variable_declaration_stmt_nodes_.type[index];
                break;
            case NodeKind::InstanceMember:
                type = ir_.instance_members_.type[index];
                break;
            case NodeKind::ConstexprMember:
                type = ir_.constexpr_members_.type[index];
                break;
            default:
                break;
        }
    }

    return destination_type(type, symbol.declaring_scope);
}

auto CppRenderer::destination_type(CppTypeId type, EnvironmentId environment)
    -> ErrorOr<TypeDestination> {
    using Result = ErrorOr<TypeDestination>;

    type = ir_.types.unqualified_type(type);
    if (type == CppTypeId{} || ir_.types.integer_type(type).is_valid()) {
        return ok<Result>(TypeDestination{type, environment});
    }

    auto symbol_result{type_symbol(type, environment)};
    RETURN_IF_ERROR(symbol_result);
    auto const symbol{*symbol_result};
    if (symbol.aliased_type != CppTypeId{}) {
        return destination_type(symbol.aliased_type, symbol.declaring_scope);
    }

    return ok<Result>(TypeDestination{type, environment});
}

auto CppRenderer::value_destination(Expr value) -> ErrorOr<TypeDestination> {
    using Result = ErrorOr<TypeDestination>;

    if (value.kind() == ExprKind::SymbolReference) {
        auto value_symbol_result{value_symbol(value)};
        RETURN_IF_ERROR(value_symbol_result);
        auto declaration_destination_result{declaration_destination(*value_symbol_result)};
        RETURN_IF_ERROR(declaration_destination_result);
        if (auto const type{*declaration_destination_result}; type.type != CppTypeId{}) {
            return ok<Result>(type);
        }
    } else if (value.kind() == ExprKind::Subscript) {
        auto value_destination_result{
            value_destination(ir_.subscript_exprs_.object[value.index()])};
        RETURN_IF_ERROR(value_destination_result);
        auto const object_type{*value_destination_result};
        if (object_type.type != CppTypeId{}) {
            return destination_type(
                ir_.types.shapes_[object_type.type.value].initializer_element_type,
                object_type.scope);
        }
    }

    return destination_type(ir_.expression_type(value), state_.current);
}

/* **************************************** */
// Expressions and declarations
/* **************************************** */
auto CppRenderer::expr_precedence(Expr expr) -> int {
    switch (expr.kind()) {
        case ExprKind::Binary:
            return expr_detail::binary_precedence(ir_.binary_exprs_.operation[expr.index()]);
        case ExprKind::Unary:
            return expr_detail::is_postfix(ir_.unary_exprs_.operation[expr.index()]) ? 12 : 11;
        case ExprKind::SizeOfType:
        case ExprKind::SizeOfExpr:
        case ExprKind::AlignOfType:
            return 11;
        default:
            return 12;
    }
}

namespace {

auto integer_bits(IntegerType type) -> std::uint32_t {
    return static_cast<std::uint32_t>(bit_count(type.width()));
}

auto integer_contains(IntegerType type, SignedMagnitude value) -> bool {
    return type.is_valid() && packed_integer_fits(value, integer_bits(type), type.is_signed());
}

auto promoted_integer_type(IntegerType type) -> IntegerType {
    return type.width() < IntegerWidth::Bits32 ? IntegerType{IntegerWidth::Bits32, true} : type;
}
}

auto CppRenderer::brace_integer_type(CppTypeId type, EnvironmentId scope) -> ErrorOr<IntegerType> {
    using Result = ErrorOr<IntegerType>;

    auto const shape{ir_.types.shapes_[type.value]};
    if (shape.unqualified_type != CppTypeId{}) {
        return ok<Result>(IntegerType{});
    }

    if (auto const integer{ir_.types.integer_type(type)}; integer.is_valid()) {
        return ok<Result>(integer);
    }

    auto symbol_result{type_symbol(type, scope)};
    RETURN_IF_ERROR(symbol_result);
    auto const symbol{*symbol_result};
    if (symbol.aliased_type != CppTypeId{}) {
        return brace_integer_type(symbol.aliased_type, symbol.declaring_scope);
    }

    return ok<Result>(IntegerType{});
}

auto CppRenderer::integer_constant(Expr const value) const -> std::optional<IntegerConstant> {
    auto constant = [&](auto const number) -> IntegerConstant {
        return {SignedMagnitude{number}, ir_.types.integer_type(ir_.expression_type(value))};
    };

    auto const index{value.index()};

    switch (value.kind()) {
        case ExprKind::I8Literal:
            return constant(ir_.numeric_literal_exprs_.i8[index]);
        case ExprKind::I16Literal:
            return constant(ir_.numeric_literal_exprs_.i16[index]);
        case ExprKind::I32Literal:
            return constant(ir_.numeric_literal_exprs_.i32[index]);
        case ExprKind::I64Literal:
            return constant(ir_.numeric_literal_exprs_.i64[index]);
        case ExprKind::U8Literal:
            return constant(ir_.numeric_literal_exprs_.u8[index]);
        case ExprKind::U16Literal:
            return constant(ir_.numeric_literal_exprs_.u16[index]);
        case ExprKind::U32Literal:
            return constant(ir_.numeric_literal_exprs_.u32[index]);
        case ExprKind::U64Literal:
            return constant(ir_.numeric_literal_exprs_.u64[index]);
        case ExprKind::Parenthesized:
            return integer_constant(ir_.parenthesized_exprs_.operand[index]);
        case ExprKind::Unary: {
            if (ir_.unary_exprs_.operation[index] != UnaryOperator::Negate) {
                return std::nullopt;
            }

            auto result{integer_constant(ir_.unary_exprs_.operand[index])};
            if (!result) {
                return std::nullopt;
            }

            result->type = promoted_integer_type(result->type);
            result->number.negative = !result->number.negative && result->number.magnitude != 0;
            if (!result->type.is_signed() || !integer_contains(result->type, result->number)) {
                return std::nullopt;
            }

            return result;
        }
        case ExprKind::Binary: {
            // Recognize the signed-minimum encoding without folding arbitrary arithmetic.
            if (ir_.binary_exprs_.operation[index] != BinaryOperator::Subtract) {
                return std::nullopt;
            }

            auto result{integer_constant(ir_.binary_exprs_.left[index])};
            auto const right{integer_constant(ir_.binary_exprs_.right[index])};
            if (!result || !right || !result->number.negative || !result->type.is_signed() ||
                result->number.magnitude !=
                    integer_range(integer_bits(result->type), result->type.is_signed())
                        .max.magnitude ||
                right->number.negative || right->number.magnitude != 1 ||
                right->type != IntegerType{IntegerWidth::Bits32, true}) {
                return std::nullopt;
            }

            ++result->number.magnitude;
            return result;
        }
        default:
            return std::nullopt;
    }
}

auto CppRenderer::append_integer_constant(std::string& output,
                                          IntegerConstant const value,
                                          IntegerEmission const emission,
                                          TypeDestination const destination,
                                          RenderContext const& ctx) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto resolved_result{destination_type(destination.type, destination.scope)};
    RETURN_IF_ERROR(resolved_result);
    auto const resolved{*resolved_result};
    auto const fits{integer_contains(ir_.types.integer_type(resolved.type), value.number)};
    if (emission == IntegerEmission::initializer && !fits) {
        return ok<Result>(false);
    }

    auto const preserve_type{emission == IntegerEmission::preserve_type || !fits};
    bool const small{preserve_type && value.type.width() < IntegerWidth::Bits32};
    bool const conversion{emission == IntegerEmission::conversion};
    bool braces{};

    if (conversion) {
        auto brace_integer_type_result{brace_integer_type(destination.type, destination.scope)};
        RETURN_IF_ERROR(brace_integer_type_result);
        braces = integer_contains(*brace_integer_type_result, value.number) &&
                 ir_.types.spelling(destination.type).find_first_of(" \t\r\n*&") ==
                     std::string_view::npos;
    }

    if (conversion) {
        if (!braces) {
            output += "static_cast<";
        }

        RETURN_IF_ERROR(append_type(output, destination.type, ctx));

        output += braces ? "{" : ">(";
    }

    if (small) {
        auto const& types{ir_.types.std};
        auto const type{value.type.is_signed()
                            ? (value.type.width() == IntegerWidth::Bits8 ? types.i8 : types.i16)
                            : (value.type.width() == IntegerWidth::Bits8 ? types.u8 : types.u16)};
        RETURN_IF_ERROR(append_type(output, type, ctx));

        output += '{';
    }

    std::string_view suffix;
    if (preserve_type && !small) {
        if (value.type.width() == IntegerWidth::Bits64) {
            if (value.type.is_signed()) {
                if constexpr (std::same_as<std::int64_t, long>) {
                    suffix = "L";
                } else {
                    suffix = "LL";
                }
            } else {
                if constexpr (std::same_as<std::uint64_t, unsigned long>) {
                    suffix = "UL";
                } else {
                    suffix = "ULL";
                }
            }
        } else if (!value.type.is_signed()) {
            suffix = "U";
        }
    } else if (!value.number.negative && !packed_integer_fits(value.number, 64, true)) {
        suffix = "ULL";
    }

    bool const signed_minimum{
        value.number.negative && value.type.width() >= IntegerWidth::Bits32 &&
        value.number == integer_range(integer_bits(value.type), value.type.is_signed()).min &&
        (preserve_type || value.type.width() == IntegerWidth::Bits64)};
    if (signed_minimum) {
        output += '(';
    }

    if (value.number.negative) {
        output += '-';
    }

    std::format_to(
        std::back_inserter(output), "{}", value.number.magnitude - (signed_minimum ? 1 : 0));
    output += suffix;

    if (signed_minimum) {
        output += " - 1)";
    }

    if (small) {
        output += '}';
    }

    if (conversion) {
        output += braces ? '}' : ')';
    }

    return ok<Result>(true);
}

auto CppRenderer::call_destinations(Syntax callee, ioj::IndexSpan arguments)
    -> ErrorOr<std::vector<TypeDestination>> {
    using Result = ErrorOr<std::vector<TypeDestination>>;

    auto symbol_result{value_symbol(callee)};
    RETURN_IF_ERROR(symbol_result);
    auto const symbol{*symbol_result};
    if (symbol.flags.overloaded() || symbol.declaration.kind() != CppDeclarationKind::function) {
        return ok<Result>(std::vector<TypeDestination>{});
    }

    auto const function{ir_.get_view(FunctionId{symbol.declaration.index()})};
    if (function.template_declaration || arguments.count > function.parameters.size()) {
        return ok<Result>(std::vector<TypeDestination>{});
    }

    // Integer arguments cannot introduce additional candidates through ADL.
    for (auto const argument : ir_.exprs(arguments)) {
        if (argument.kind() != SyntaxKind::expression) {
            return ok<Result>(std::vector<TypeDestination>{});
        }

        if (!integer_constant(argument.expression())) {
            auto value_destination_result{value_destination(argument.expression())};
            RETURN_IF_ERROR(value_destination_result);
            if (!ir_.types.integer_type(value_destination_result->type).is_valid()) {
                return ok<Result>(std::vector<TypeDestination>{});
            }
        }
    }

    std::vector<TypeDestination> destinations;
    destinations.reserve(function.parameters.size());

    for (auto const parameter : function.parameters) {
        auto destination_type_result{
            destination_type(ir_.get_view(parameter).type, symbol.declaring_scope)};
        RETURN_IF_ERROR(destination_type_result);
        auto const type{*destination_type_result};
        destinations.push_back(type);
    }

    return ok<Result>(std::move(destinations));
}

auto CppRenderer::aggregate_members(TypeDestination type) -> ErrorOr<std::vector<SymbolBinding>> {
    using Result = ErrorOr<std::vector<SymbolBinding>>;

    auto symbol_result{type_symbol(type.type, type.scope)};
    RETURN_IF_ERROR(symbol_result);
    auto symbol{*symbol_result};

    while (symbol.aliased_type != CppTypeId{}) {
        ASSIGN_OR_RETURN(symbol, type_symbol(symbol.aliased_type, symbol.declaring_scope));
    }

    auto const node{symbol.declaration.node()};
    if (!node || node->kind() != NodeKind::Struct) {
        return ok<Result>(std::vector<SymbolBinding>{});
    }

    auto const index{node->index()};
    if (ir_.struct_nodes_.bases[index].count != 0 ||
        ir_.struct_nodes_.template_declaration[index]) {
        return ok<Result>(std::vector<SymbolBinding>{});
    }

    bool public_members{true};
    std::vector<SymbolBinding> members;

    for (auto const child : ir_.nodes(ir_.struct_nodes_.children[index])) {
        switch (child.kind()) {
            case NodeKind::InstanceMember:
                if (!public_members) {
                    return ok<Result>(std::vector<SymbolBinding>{});
                }

                members.push_back({.declaration = CppDeclarationId{child},
                                   .declaring_scope = symbol.introduced_scope});
                break;
            case NodeKind::AccessSpecifier:
                public_members = ir_.access_specifier_nodes_.access[child.index()] ==
                                 lispb::LanguageKeyword::Public;
                break;
            case NodeKind::UsingDeclaration:
            case NodeKind::ConstexprMember:
            case NodeKind::BlankLine:
            case NodeKind::LineComment:
            case NodeKind::StaticAssert:
                break;
            default:
                return ok<Result>(std::vector<SymbolBinding>{});
        }
    }

    return ok<Result>(std::move(members));
}

auto CppRenderer::append_initializer(std::string& output,
                                     Syntax const value,
                                     CppTypeId const destination,
                                     RenderContext const& ctx,
                                     int const minimum) -> DiagnosticId {
    return append_initializer(
        output, value, TypeDestination{destination, state_.current}, ctx, minimum);
}

auto CppRenderer::append_initializer(std::string& output,
                                     Syntax const value,
                                     TypeDestination destination,
                                     RenderContext const& ctx,
                                     int const minimum) -> DiagnosticId {
    using Result = DiagnosticId;

    ASSIGN_OR_RETURN(destination, destination_type(destination.type, destination.scope));
    if (value.kind() == SyntaxKind::expression) {
        if (auto const constant{integer_constant(value.expression())}; constant) {
            auto append_integer_constant_result{append_integer_constant(
                output, *constant, IntegerEmission::initializer, destination, ctx)};
            RETURN_IF_ERROR(append_integer_constant_result);
            if (*append_integer_constant_result) {
                return {};
            }
        }
    }

    if (value.kind() == SyntaxKind::initializer_list) {
        return append_initializer_list(
            output, ir_.initializer_exprs_.elements[value.index()], destination, ctx);
    }

    return append_expr(output, value, ctx, minimum);
}

auto CppRenderer::append_initializer_list(std::string& output,
                                          ioj::IndexSpan const elements,
                                          TypeDestination destination,
                                          RenderContext const& ctx) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const values{ir_.exprs(elements)};
    ASSIGN_OR_RETURN(destination, destination_type(destination.type, destination.scope));
    auto element_type{destination};
    if (element_type.type != CppTypeId{}) {
        if (auto const type{ir_.types.shapes_[element_type.type.value].initializer_element_type};
            type != CppTypeId{}) {
            ASSIGN_OR_RETURN(element_type, destination_type(type, destination.scope));
        }
    }

    auto members_result{aggregate_members(destination)};
    RETURN_IF_ERROR(members_result);
    auto const members{std::move(*members_result)};
    // Brace elision can consume several values for one non-scalar member.
    bool positional_members_known{true};

    for (auto member : members) {
        auto declaration_destination_result{declaration_destination(member)};
        RETURN_IF_ERROR(declaration_destination_result);
        if (!ir_.types.integer_type(declaration_destination_result->type).is_valid()) {
            positional_members_known = false;
            break;
        }
    }

    output += '{';
    auto const count{values.size()};
    for (std::size_t member_index{}; member_index < count; ++member_index) {
        if (member_index != 0) {
            output += ", ";
        }

        auto type{element_type};
        if (!positional_members_known) {
            type = {};
        } else if (member_index < members.size()) {
            ASSIGN_OR_RETURN(type, declaration_destination(members[member_index]));
        }

        RETURN_IF_ERROR(append_initializer(output, values[member_index], type, ctx, 1));
    }
    output += '}';
    return {};
}

auto CppRenderer::append_wrapped_initializer(std::string& output,
                                             Syntax value,
                                             TypeDestination destination,
                                             RenderContext const& ctx) -> DiagnosticId {
    using Result = DiagnosticId;

    output += '{';
    RETURN_IF_ERROR(append_initializer(output, value, destination, ctx));
    output += '}';
    return {};
}

auto CppRenderer::append_arguments(std::string& output,
                                   RenderContext const& ctx,
                                   ioj::IndexSpan range,
                                   int minimum) -> DiagnosticId {
    using Result = DiagnosticId;

    bool first{true};

    for (auto const argument : ir_.exprs(range)) {
        if (!first) {
            output += ", ";
        }

        RETURN_IF_ERROR(append_expr(output, argument, ctx, minimum));

        first = false;
    }

    return {};
}

auto CppRenderer::append_expr(std::string& output,
                              Expr expr,
                              RenderContext const& ctx,
                              int minimum,
                              bool equal) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const index{expr.index()};
    auto const precedence{expr_precedence(expr)};
    auto const parenthesize{precedence < minimum || (equal && precedence == minimum)};
    if (parenthesize) {
        output += '(';
    }

    switch (expr.kind()) {
        case ExprKind::Parenthesized:
            output += '(';
            RETURN_IF_ERROR(append_expr(output, ir_.parenthesized_exprs_.operand[index], ctx));

            output += ')';
            break;
        case ExprKind::Literal:
            output += ir_.strings.view(ir_.literal_exprs_.spelling[index]);
            break;
        case ExprKind::BooleanLiteral:
            output += index != 0 ? "true" : "false";
            break;
        case ExprKind::I8Literal:
        case ExprKind::I16Literal:
        case ExprKind::I32Literal:
        case ExprKind::I64Literal:
        case ExprKind::U8Literal:
        case ExprKind::U16Literal:
        case ExprKind::U32Literal:
        case ExprKind::U64Literal: {
            auto append_integer_constant_result{append_integer_constant(
                output, *integer_constant(expr), IntegerEmission::preserve_type, {}, ctx)};
            RETURN_IF_ERROR(append_integer_constant_result);

            break;
        }
        case ExprKind::F32Literal:
            expr_detail::append_floating_literal(output, ir_.numeric_literal_exprs_.f32[index]);
            break;
        case ExprKind::F64Literal:
            expr_detail::append_floating_literal(output, ir_.numeric_literal_exprs_.f64[index]);
            break;
        case ExprKind::StringLiteral:
            output += '"';
            append_escaped_cpp_string(output, ir_.strings.view(ir_.string_literal_exprs_[index]));
            output += '"';
            break;
        case ExprKind::Call: {
            RETURN_IF_ERROR(append_expr(output, ir_.call_exprs_.callee[index], ctx, 12));

            output += '(';
            auto const arguments{ir_.call_exprs_.arguments[index]};
            auto destinations_result{call_destinations(ir_.call_exprs_.callee[index], arguments)};
            RETURN_IF_ERROR(destinations_result);
            auto const destinations{std::move(*destinations_result)};
            std::size_t argument_index{};

            for (auto const argument : ir_.exprs(arguments)) {
                if (argument_index != 0) {
                    output += ", ";
                }

                auto const type{argument_index < destinations.size() ? destinations[argument_index]
                                                                     : TypeDestination{}};
                RETURN_IF_ERROR(append_initializer(output, argument, type, ctx, 1));

                ++argument_index;
            }

            output += ')';
            break;
        }
        case ExprKind::MemberAccess:
            RETURN_IF_ERROR(append_expr(output, ir_.member_exprs_.object[index], ctx, 12));

            output += '.';
            output += ir_.strings.view(ir_.member_exprs_.member[index]);
            break;
        case ExprKind::Subscript:
            RETURN_IF_ERROR(append_expr(output, ir_.subscript_exprs_.object[index], ctx, 12));

            output += '[';
            RETURN_IF_ERROR(append_expr(output, ir_.subscript_exprs_.index[index], ctx, 1));

            output += ']';
            break;
        case ExprKind::Binary: {
            auto const operation{ir_.binary_exprs_.operation[index]};
            auto const right_associative{precedence == 1};
            auto append_operand = [&](Expr operand, bool right) -> DiagnosticId {
                auto const conjunction{
                    operation == BinaryOperator::LogicalOr && operand.kind() == ExprKind::Binary &&
                    ir_.binary_exprs_.operation[operand.index()] == BinaryOperator::LogicalAnd};
                return append_expr(output,
                                   operand,
                                   ctx,
                                   conjunction ? expr_precedence(operand) : precedence,
                                   right != right_associative || conjunction);
            };

            RETURN_IF_ERROR(append_operand(ir_.binary_exprs_.left[index], false));

            output += ' ';
            output += to_serialized_string(operation);
            output += ' ';

            RETURN_IF_ERROR(append_operand(ir_.binary_exprs_.right[index], true));

            break;
        }
        case ExprKind::Unary: {
            auto const operation{ir_.unary_exprs_.operation[index]};
            auto const operand{ir_.unary_exprs_.operand[index]};
            if (expr_detail::is_postfix(operation)) {
                RETURN_IF_ERROR(append_expr(output, operand, ctx, precedence));
                output += to_display_string(operation);
            } else {
                output += to_display_string(operation);
                RETURN_IF_ERROR(append_expr(output, operand, ctx, precedence, true));
            }

            break;
        }
        case ExprKind::SizeOfType:
            output += "sizeof(";
            RETURN_IF_ERROR(append_type(output, ir_.size_of_types_[index], ctx));
            output += ')';
            break;
        case ExprKind::SizeOfExpr:
            output += "sizeof(";
            RETURN_IF_ERROR(append_expr(output, ir_.size_of_operands_[index], ctx));
            output += ')';
            break;
        case ExprKind::AlignOfType:
            output += "alignof(";
            RETURN_IF_ERROR(append_type(output, ir_.align_of_types_[index], ctx));
            output += ')';
            break;
        case ExprKind::StaticCast: {
            auto const target{ir_.cast_exprs_.type[index]};
            auto const operand{ir_.cast_exprs_.operand[index]};
            if (auto const constant{integer_constant(operand)}) {
                auto append_integer_constant_result2{append_integer_constant(
                    output, *constant, IntegerEmission::conversion, {target, state_.current}, ctx)};
                RETURN_IF_ERROR(append_integer_constant_result2);

                break;
            }

            output += "static_cast<";
            RETURN_IF_ERROR(append_type(output, target, ctx));

            output += ">(";
            RETURN_IF_ERROR(append_initializer(output, operand, target, ctx, 1));

            output += ')';
            break;
        }
        case ExprKind::InitializerList:
            if (auto const type{ir_.initializer_exprs_.type[index]}) {
                RETURN_IF_ERROR(append_type(output, *type, ctx));
            }

            RETURN_IF_ERROR(append_initializer_list(
                output,
                ir_.initializer_exprs_.elements[index],
                {ir_.initializer_exprs_.type[index].value_or(CppTypeId{}), state_.current},
                ctx));

            break;
        case ExprKind::SymbolReference:
            RETURN_IF_ERROR(append_expr(output, ir_.symbol_references_[index], ctx));

            break;
        case ExprKind::Invalid:
            std::unreachable();
    }

    if (parenthesize) {
        output += ')';
    }

    return {};
}

auto CppRenderer::append_template(std::string& output,
                                  TemplateId declaration,
                                  RenderContext const& ctx) -> DiagnosticId {
    using Result = DiagnosticId;

    assert(declaration);

    auto const row{declaration.index()};
    output += "template <";

    if (declaration.kind() == TemplateKind::parameters) {
        auto const range{ir_.templates_.parameters[row]};
        auto const end{range.end()};

        for (auto position{range.offset}; position < end; ++position) {
            if (position != range.offset) {
                output += ", ";
            }

            auto const parameter{ir_.template_parameter_references_[position]};
            auto const index{parameter.index()};

            switch (parameter.kind()) {
                case TemplateParameterKind::type: {
                    output += "typename";
                    auto const name{ir_.type_template_parameters_.name[index]};
                    if (name.value != 0) {
                        output += ' ';
                        output += ir_.strings.view(name);
                    }
                    break;
                }
                case TemplateParameterKind::value: {
                    RETURN_IF_ERROR(
                        append_type(output, ir_.value_template_parameters_.type[index], ctx));

                    auto const name{ir_.value_template_parameters_.name[index]};
                    if (name.value != 0) {
                        output += ' ';
                        output += ir_.strings.view(name);
                    }
                    break;
                }
            }

            auto const name{parameter.kind() == TemplateParameterKind::type
                                ? ir_.type_template_parameters_.name[index]
                                : ir_.value_template_parameters_.name[index]};
            if (name.value != 0) {
                state_.environments.declare(state_.current, name, CppDeclarationId{parameter});
            }
        }
    }

    output += '>';
    return {};
}

auto CppRenderer::append_parameters(std::string& output,
                                    std::span<FunctionParameterId const> parameters,
                                    RenderContext const& ctx) -> DiagnosticId {
    using Result = DiagnosticId;

    output += '(';
    auto const count{parameters.size()};

    for (std::size_t p{}; p < count; ++p) {
        if (p != 0) {
            output += ", ";
        }

        auto const parameter{parameters[p]};
        auto const view{ir_.get_view(parameter)};
        RETURN_IF_ERROR(append_type(output, view.type, ctx));

        auto const name{view.name};
        if (name.value != 0) {
            output += ' ';
            output += ir_.strings.view(name);
            state_.environments.declare(state_.current, name, CppDeclarationId{parameter});
        }
    }

    output += ')';
    return {};
}

auto CppRenderer::signature(std::uint32_t index,
                            RenderContext const& ctx,
                            EnvironmentId& environment) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    auto const function{ir_.get_view(FunctionId{index})};
    auto const implementation{function.implementation};
    auto const receiver{function.receiver};
    std::string output;

    if (function.flags.is_nodiscard()) {
        output += "[[nodiscard]] ";
    }

    auto& state{state_};
    EnvironmentGuard const guard{state.current, state.current};
    auto const enclosing{state.current};
    auto template_environment_result{
        state.environments.append(diagnostics_, enclosing, EnvironmentKind::template_)};
    RETURN_IF_ERROR(template_environment_result);
    auto const template_environment{*template_environment_result};
    state.current = template_environment;
    std::string template_text;

    if (auto const declaration{function.template_declaration}) {
        RETURN_IF_ERROR(append_template(template_text, declaration, ctx));
    }

    if (receiver == FunctionReceiver::static_) {
        output += "static ";
    }

    if (function.flags.is_constexpr()) {
        output += "constexpr ";
    }

    if (function.kind == FunctionKind::ordinary) {
        RETURN_IF_ERROR(append_type(output, function.return_type, ctx));
        output += ' ';
    } else if (function.kind == FunctionKind::trailing_return) {
        output += "auto ";
    } else if (function.kind == FunctionKind::explicit_constructor) {
        output += "explicit ";
    }

    RETURN_IF_ERROR(append_expr(output, function.name, ctx));

    auto function_environment_result{
        state.environments.append(diagnostics_, template_environment, EnvironmentKind::function)};
    RETURN_IF_ERROR(function_environment_result);
    auto const function_environment{*function_environment_result};

    state.current = function_environment;
    environment = function_environment;

    RETURN_IF_ERROR(append_parameters(output, function.parameters, ctx));

    switch (receiver) {
        case FunctionReceiver::unqualified:
        case FunctionReceiver::static_:
            break;
        case FunctionReceiver::const_:
            output += " const";
            break;
    }

    if (function.exception_kind == FunctionExceptionKind::noexcept_) {
        output += " noexcept";
    }

    if (function.kind == FunctionKind::trailing_return) {
        output += " -> ";
        RETURN_IF_ERROR(append_type(output, function.return_type, ctx));
    }

    if (implementation.kind == FunctionImplementationKind::body) {
        auto const members{implementation.initializer_members};
        auto const values{implementation.initializer_values};
        auto const count{members.size()};

        for (std::size_t m{}; m < count; ++m) {
            auto const name{members[m]};
            output += m == 0 ? " : " : ", ";
            output += ir_.strings.view(name);
            auto const member{state.environments.lookup_local(enclosing, name)};
            TypeDestination type{};
            if (member.status == LookupStatus::found) {
                ASSIGN_OR_RETURN(type, declaration_destination(member.symbol));
            }

            RETURN_IF_ERROR(append_wrapped_initializer(output, values[m], type, ctx));
        }
    }

    if (!template_text.empty()) {
        template_text += '\n';
        output.insert(0, template_text);
    }

    if (ioj::is_any(implementation.kind,
                    {FunctionImplementationKind::defaulted, FunctionImplementationKind::deleted})) {
        output += " = ";
        output +=
            implementation.kind == FunctionImplementationKind::defaulted ? "default" : "delete";
    }

    return ok<Result>(std::move(output));
}

auto CppRenderer::append_node(std::string& output, NodeId node, RenderContext const& ctx)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto& state{state_};
    EnvironmentGuard const scope_guard{state.current, state.current};
    auto const enclosing{state.current};
    auto const i{node.index()};
    auto close = [&](std::string_view text) {
        output += '\n';
        output += text;
    };

    auto type = [&](CppTypeId id) -> DiagnosticId { return append_type(output, id, ctx); };
    auto text = [&](StringId id) { output += ir_.strings.view(id); };
    auto expr = [&](Syntax id) -> DiagnosticId { return append_expr(output, id, ctx); };
    auto scoped_nodes = [&](ioj::IndexSpan children) -> DiagnosticId {
        using Result = DiagnosticId;

        auto block_environment_result{block_environment(ir_.nodes(children))};
        RETURN_IF_ERROR(block_environment_result);
        EnvironmentGuard const guard{state.current, *block_environment_result};

        return append_nodes(output, ir_.nodes(children), ctx);
    };

    auto template_prefix = [&](TemplateId declaration) -> DiagnosticId {
        using Result = DiagnosticId;

        if (declaration) {
            ASSIGN_OR_RETURN(
                state.current,
                state.environments.append(diagnostics_, state.current, EnvironmentKind::template_));
            RETURN_IF_ERROR(append_template(output, declaration, ctx));

            output += '\n';
        }

        return {};
    };

    auto include = [&](std::string_view path, bool system) {
        output += "#include ";
        output += system ? '<' : '"';
        output += path;
        output += system ? '>' : '"';
    };

    auto initialize = [&](Syntax value, CppTypeId destination) -> DiagnosticId {
        if (value.kind() == SyntaxKind::initializer_list) {
            return append_initializer_list(output,
                                           ir_.initializer_exprs_.elements[value.index()],
                                           {destination, state_.current},
                                           ctx);
        }

        return append_wrapped_initializer(output, value, {destination, state_.current}, ctx);
    };

    auto member = [&](auto const& members, std::string_view prefix) {
        output += prefix;
        type(members.type[i]);
        output += ' ';
        output += ir_.strings.view(members.name[i]);

        if (auto const initializer{members.initializer[i]}) {
            initialize(initializer, members.type[i]);
        }

        output += ';';
    };

    switch (node.kind()) {
        case NodeKind::Raw:
            output += ir_.strings.view(ir_.raw_nodes_.text[i]);
            break;
        case NodeKind::RawLines: {
            auto const range{ir_.raw_lines_nodes_.lines[i]};
            auto const end{range.end()};

            for (auto line{range.offset}; line < end; ++line) {
                if (line != range.offset) {
                    output += '\n';
                }

                output += ir_.strings.view(ir_.raw_lines_[line]);
            }
            break;
        }
        case NodeKind::BlankLine:
            output += '\n';
            break;
        case NodeKind::LineComment:
            output += "// " + std::string{ir_.strings.view(ir_.line_comment_nodes_.text[i])};
            break;
        case NodeKind::IfStmt:
            output += ir_.if_stmt_nodes_.is_constexpr[i] ? "if constexpr (" : "if (";
            RETURN_IF_ERROR(expr(ir_.if_stmt_nodes_.condition[i]));
            output += ") {\n";
            RETURN_IF_ERROR(scoped_nodes(ir_.if_stmt_nodes_.then_children[i]));
            if (auto const children{ir_.if_stmt_nodes_.else_children[i]}) {
                close("} else {\n");
                RETURN_IF_ERROR(scoped_nodes(*children));
            }

            close("}");
            break;
        case NodeKind::SwitchStmt: {
            auto const& switches{ir_.switch_stmt_nodes_};
            output += "switch (";
            RETURN_IF_ERROR(expr(switches.conditions[i]));
            output += ") {";

            auto const range{switches.case_ranges[i]};
            auto const end{range.end()};
            for (auto row{range.offset}; row < end; ++row) {
                output += '\n';
                if (auto const label{switches.case_labels[row]}) {
                    output += "case ";
                    RETURN_IF_ERROR(expr(label));
                } else {
                    output += "default";
                }

                auto const braced{(switches.case_braced[row / 8] >> (row % 8)) & 1u};
                output += braced ? ": {\n" : ":\n";
                RETURN_IF_ERROR(scoped_nodes(switches.case_bodies[row]));

                if (braced) {
                    close("}");
                }
            }

            close("}");
            break;
        }
        case NodeKind::ExprStmt:
            RETURN_IF_ERROR(expr(ir_.expr_stmt_nodes_.expr[i]));

            output += ';';
            break;
        case NodeKind::DeclarationMacro:
            RETURN_IF_ERROR(expr(ir_.declaration_macros_[i]));

            output += ';';
            break;
        case NodeKind::ReturnStmt:
            output += "return";
            if (auto const value{ir_.return_stmt_nodes_.expr[i]}) {
                output += ' ';
                RETURN_IF_ERROR(append_initializer(output, *value, ctx.return_destination, ctx));
            }

            output += ';';
            break;
        case NodeKind::VariableDeclarationStmt: {
            auto const& variables{ir_.variable_declaration_stmt_nodes_};
            RETURN_IF_ERROR(template_prefix(variables.template_declaration[i]));

            auto const flags{variables.flags[i]};
            if (flags.is_inline()) {
                output += "inline ";
            }

            if (flags.is_constexpr()) {
                output += "constexpr ";
            }

            RETURN_IF_ERROR(type(variables.type[i]));

            output += ' ';
            RETURN_IF_ERROR(expr(variables.name[i]));

            declare_name(enclosing, variables.name[i], CppDeclarationId{node});
            if (auto const initializer{variables.initializer[i]}) {
                RETURN_IF_ERROR(initialize(*initializer, variables.type[i]));

            } else {
                output += "{}";
            }

            output += ';';
            break;
        }
        case NodeKind::StaticAssert:
            output += "static_assert(";
            RETURN_IF_ERROR(expr(ir_.static_assert_nodes_.condition[i]));

            output += ");";
            break;
        case NodeKind::AccessSpecifier: {
            output += to_serialized_string(ir_.access_specifier_nodes_.access[i]);
            output += ':';
            break;
        }
        case NodeKind::Include: {
            auto const path{ir_.strings.view(ir_.include_nodes_.path[i])};
            include(path, include_is_system(path, ir_.include_nodes_.style[i]));
            break;
        }
        case NodeKind::IncludeDependencies: {
            bool first_group{true};

            for (auto const& group : ctx.include_groups) {
                if (!first_group) {
                    output += "\n\n";
                }

                bool first{true};

                for (auto const& path : group) {
                    if (!first) {
                        output += '\n';
                    }

                    include(path, include_is_system(path));
                    first = false;
                }

                first_group = false;
            }
            break;
        }
        case NodeKind::ForwardDeclaration:
            RETURN_IF_ERROR(
                template_prefix(ir_.forward_declaration_nodes_.template_declaration[i]));

            output += "struct ";
            RETURN_IF_ERROR(expr(ir_.forward_declaration_nodes_.name[i]));

            output += ';';
            break;
        case NodeKind::UsingDeclaration:
            if (ir_.using_declaration_nodes_.name[i].value == 0) {
                auto const imported{ir_.using_declaration_nodes_.type[i]};
                auto const shape{ir_.types.shapes_[imported.value]};
                auto const components{std::span{ir_.types.name_components_}.subspan(
                    shape.parts.offset, shape.parts.count)};
                auto target_result{resolve_name(components, shape.origin, state_.current)};
                RETURN_IF_ERROR(target_result);
                auto const target{*target_result};
                if (target.prefix_size == components.size() &&
                    target.symbol.declaring_scope == state_.current &&
                    !in_record_scope(state_.current)) {
                    break;
                }

                output += "using ";
                RETURN_IF_ERROR(
                    append_name(output, components.first(components.size() - 1), shape.origin));

                output += "::";
                text(components.back());
                output += ';';
                break;
            }

            RETURN_IF_ERROR(template_prefix(ir_.using_declaration_nodes_.template_declaration[i]));
            output += "using ";
            text(ir_.using_declaration_nodes_.name[i]);
            output += " = ";
            RETURN_IF_ERROR(type(ir_.using_declaration_nodes_.type[i]));

            output += ';';
            break;
        case NodeKind::InstanceMember:
            member(ir_.instance_members_, "");
            break;
        case NodeKind::ConstexprMember: {

            member(ir_.constexpr_members_, "static constexpr ");
            break;
        }
        case NodeKind::Function: {
            auto const function{ir_.get_view(FunctionId{i})};
            EnvironmentId function_environment;
            auto signature_result{signature(i, ctx, function_environment)};
            RETURN_IF_ERROR(signature_result);
            output += *signature_result;
            auto const implementation{function.implementation};
            if (implementation.kind != FunctionImplementationKind::body) {
                output += ';';
                break;
            }

            auto const body{implementation.body};
            state.current = function_environment;
            ASSIGN_OR_RETURN(state.current, block_environment(body));
            auto body_context{ctx};
            ASSIGN_OR_RETURN(body_context.return_destination,
                             destination_type(function.return_type, function_environment));

            output += " {\n";
            RETURN_IF_ERROR(append_nodes(output, body, body_context));

            close("}");
            break;
        }
        case NodeKind::Enum: {
            output += "enum class ";
            text(ir_.enum_nodes_.name[i]);

            if (auto const underlying{ir_.enum_nodes_.underlying_type[i]};
                underlying != CppTypeId{} && !ir_.types.spelling(underlying).empty()) {
                output += " : ";
                RETURN_IF_ERROR(type(underlying));
            }

            output += " {\n";
            auto const range{ir_.enum_nodes_.values[i]};
            auto const end{range.end()};

            for (auto e{range.offset}; e < end; ++e) {
                text(ir_.enum_nodes_.enumerator_name[e]);

                if (auto const initializer{ir_.enum_nodes_.enumerator_initializer[e]}) {
                    output += " = ";
                    RETURN_IF_ERROR(append_initializer(
                        output, initializer, ir_.enum_nodes_.underlying_type[i], ctx));
                }

                output += ',';
                if (e + 1 < end) {
                    output += '\n';
                }
            }

            close("};");
            break;
        }
        case NodeKind::Struct: {
            RETURN_IF_ERROR(template_prefix(ir_.struct_nodes_.template_declaration[i]));
            output += "struct ";
            RETURN_IF_ERROR(expr(ir_.struct_nodes_.name[i]));

            bool first{true};

            for (auto const base : ir_.type_list(ir_.struct_nodes_.bases[i])) {
                output += first ? " : " : ", ";
                RETURN_IF_ERROR(type(base));

                first = false;
            }

            state.current = state.node_environments.at(RenderState::node_key(node, enclosing));
            output += " {\n";
            RETURN_IF_ERROR(append_nodes(output, ir_.nodes(ir_.struct_nodes_.children[i]), ctx));

            close("};");
            break;
        }
        case NodeKind::Namespace: {
            std::string const name{ir_.strings.view(ir_.namespace_nodes_.name[i])};
            output += "namespace ";
            output += name;
            output += " {\n";
            state.current = state.node_environments.at(RenderState::node_key(node, enclosing));
            RETURN_IF_ERROR(append_nodes(output, ir_.nodes(ir_.namespace_nodes_.children[i]), ctx));

            close("} // namespace");
            output += ' ';
            output += name;
            break;
        }
        case NodeKind::Invalid:
            std::unreachable();
    }

    return {};
}

auto CppRenderer::append_nodes(std::string& output,
                               std::span<NodeId const> values,
                               RenderContext const& ctx) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const start{output.size()};

    for (auto const node : values) {
        auto const before_separator{output.size()};
        if (output.size() != start && output.back() != '\n') {
            output += '\n';
        }

        auto const before_node{output.size()};
        RETURN_IF_ERROR(append_node(output, node, ctx));

        if (output.size() == before_node) {
            output.resize(before_separator);
        }
    }

    return {};
}

auto CppRenderer::expr_precedence(Syntax syntax) -> int {
    return syntax.kind() == SyntaxKind::expression ? expr_precedence(syntax.expression()) : 12;
}

auto CppRenderer::append_expr(std::string& output,
                              Syntax syntax,
                              RenderContext const& ctx,
                              int minimum,
                              bool equal) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const index{syntax.index()};

    switch (syntax.kind()) {
        case SyntaxKind::expression:
            RETURN_IF_ERROR(append_expr(output, syntax.expression(), ctx, minimum, equal));

            break;
        case SyntaxKind::name:
            output += ir_.strings.view(ir_.named_exprs_.spelling[index]);
            break;
        case SyntaxKind::type_reference:
            RETURN_IF_ERROR(append_type(output, CppTypeId{index}, ctx));

            break;
        case SyntaxKind::macro_invocation:
            RETURN_IF_ERROR(append_expr(output, ir_.call_exprs_.callee[index], ctx));

            output += '(';
            RETURN_IF_ERROR(append_arguments(output, ctx, ir_.call_exprs_.arguments[index], 1));

            output += ')';
            break;
        case SyntaxKind::template_id:
            RETURN_IF_ERROR(append_expr(output, ir_.template_id_exprs_.callee[index], ctx, 12));

            output += '<';
            RETURN_IF_ERROR(
                append_arguments(output, ctx, ir_.template_id_exprs_.arguments[index], 7));

            output += '>';
            break;
        case SyntaxKind::member_name:
            RETURN_IF_ERROR(append_expr(output, ir_.member_exprs_.object[index], ctx, 12));

            output += '.';
            output += ir_.strings.view(ir_.member_exprs_.member[index]);
            break;
        case SyntaxKind::scope_name:
            RETURN_IF_ERROR(append_type(output, ir_.scope_name_owners_[index], ctx));

            output += "::";
            output += ir_.strings.view(ir_.scope_name_members_[index]);
            break;
        case SyntaxKind::initializer_list:
            RETURN_IF_ERROR(
                append_initializer_list(output, ir_.initializer_exprs_.elements[index], {}, ctx));

            break;
        case SyntaxKind::designated_initializer:
            output += '.';
            output += ir_.strings.view(ir_.designated_members_[index]);
            output += " = ";
            RETURN_IF_ERROR(append_expr(output, ir_.designated_values_[index], ctx, 1));

            break;
        case SyntaxKind::invalid:
            std::unreachable();
    }

    return {};
}

} // namespace lispb::cpp
