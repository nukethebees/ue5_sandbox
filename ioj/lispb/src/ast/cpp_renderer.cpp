#include <lispb/cpp/cpp_renderer.h>

#include <ioj/expected.h>
#include <ioj/is_any.h>

#include <lispb/cpp/access_indentation.h>
#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/environment_guard.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/expr_kind.h>
#include <lispb/cpp/function_body_layout.h>
#include <lispb/cpp/function_disposition_placement.h>
#include <lispb/cpp/function_exception_id.h>
#include <lispb/cpp/function_exception_kind.h>
#include <lispb/cpp/function_implementation_id.h>
#include <lispb/cpp/function_implementation_kind.h>
#include <lispb/cpp/function_kind.h>
#include <lispb/cpp/function_opening_brace_placement.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/function_requires_placement.h>
#include <lispb/cpp/function_template_placement.h>
#include <lispb/cpp/function_trailing_return_placement.h>
#include <lispb/cpp/include.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/ir/range.h>
#include <lispb/cpp/ir/range_storage.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_kind.h>
#include <lispb/cpp/return_syntax.h>
#include <lispb/cpp/template_kind.h>
#include <lispb/cpp/template_parameter_kind.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/cpp_string.h>
#include <lispb/diagnostics.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <iterator>
#include <limits>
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
auto untemplated(std::string_view name) -> std::string {
    std::string result;
    unsigned depth{};
    for (auto const character : name) {
        if (character == '<') {
            ++depth;
        } else if (character == '>' && depth != 0) {
            --depth;
        } else if (depth == 0) {
            result += character;
        }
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
        case BinaryOperator::logical_or:
            return 1;
        case BinaryOperator::logical_and:
            return 2;
        case BinaryOperator::bitwise_or:
            return 3;
        case BinaryOperator::bitwise_and:
            return 4;
        case BinaryOperator::equal:
        case BinaryOperator::not_equal:
            return 5;
        case BinaryOperator::greater_equal:
        case BinaryOperator::greater:
        case BinaryOperator::less:
        case BinaryOperator::less_equal:
            return 6;
        case BinaryOperator::three_way:
            return 7;
        case BinaryOperator::shift_left:
            return 8;
        case BinaryOperator::subtract:
        case BinaryOperator::add:
            return 9;
        case BinaryOperator::multiply:
        case BinaryOperator::divide:
            return 10;
    }
    std::unreachable();
}
}

/* **************************************** */
// Entry points
/* **************************************** */
CppRenderer::CppRenderer(CppIR const& ir, std::string_view indent_text)
    : ir_{ir}
    , indent_text_{indent_text} {}
auto CppRenderer::render(Diagnostics& diagnostics, Expr expr, RenderContext const& ctx)
    -> ErrorOr<std::string> {

    state_.clear();
    return expression(diagnostics, expr, ctx);
}
auto CppRenderer::render(Diagnostics& diagnostics, NodeId node, RenderContext const& ctx)
    -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    state_.clear();
    if (auto error{initialize_environments(diagnostics, std::span{&node, 1})}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    std::string output;
    if (auto error{append_node(diagnostics, output, node, ctx)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    return ioj::ok<Result>(std::move(output));
}
auto CppRenderer::render(Diagnostics& diagnostics, CppFileId file) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    state_.clear();
    auto const row{ir_.files.index(file)};
    auto const file_nodes{ir_.files.nodes(file)};
    auto const flags{ir_.files.flags[row]};
    std::vector<TypeDependencyId> dependencies;
    for (auto const node : file_nodes) {
        ir_.collect_dependencies(node, dependencies);
    }
    std::vector<std::string_view> paths;
    for (auto const dependency : dependencies) {
        if (auto const header{ir_.types.dependency_header(dependency)}) {
            auto const place{std::ranges::lower_bound(paths, *header)};
            if (place == paths.end() || *place != *header) {
                paths.insert(place, *header);
            }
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
    if (auto error{initialize_environments(diagnostics, file_nodes)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    RenderContext const ctx{.include_groups = include_groups};
    std::string output;
    if (flags.clang_format_off()) {
        output += "// clang-format off\n";
    }
    output += "// This file is autogenerated. Do not edit by hand.\n";
    if (ir_.files.source[row].value != 0) {
        output += "// Source: ";
        output += ir_.strings.view(ir_.files.source[row]);
    } else {
        output += "// Edit lispb/schema and regenerate it instead.";
    }
    for (auto const prologue : ir_.files.prologue(file)) {
        output += "\n\n";
        output += ir_.strings.view(prologue);
    }
    if (flags.pragma_once()) {
        output += "\n\n#pragma once";
    }
    if (!file_nodes.empty()) {
        output += "\n\n";
        if (auto error{append_nodes(diagnostics, output, file_nodes, ctx, 1)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }
    }
    for (auto const epilogue : ir_.files.epilogue(file)) {
        output += "\n\n";
        output += ir_.strings.view(epilogue);
    }
    while (!output.empty() && output.back() == '\n') {
        output.pop_back();
    }
    output += '\n';
    if (flags.clang_format_off()) {
        output += "// clang-format on\n";
    }
    return ioj::ok<Result>(std::move(output));
}
auto CppRenderer::render_nodes(Diagnostics& diagnostics,
                               std::span<NodeId const> values,
                               RenderContext const& ctx,
                               int newlines) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    state_.clear();
    if (auto error{initialize_environments(diagnostics, values)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    std::string output;
    if (auto error{append_nodes(diagnostics, output, values, ctx, newlines)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    return ioj::ok<Result>(std::move(output));
}

/* **************************************** */
// Formatting
/* **************************************** */
void CppRenderer::append_indent(std::string& output, RenderContext const& ctx) const {
    for (int level{}; level < ctx.indent_level; ++level) {
        output += indent_text_;
    }
}
void CppRenderer::append_indented(std::string& output,
                                  std::string_view text,
                                  RenderContext const& ctx) const {
    bool line_start{true};
    for (auto const character : text) {
        if (line_start && character != '\n') {
            append_indent(output, ctx);
        }
        output += character;
        line_start = character == '\n';
    }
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
auto CppRenderer::append_type(Diagnostics& diagnostics,
                              std::string& output,
                              CppTypeId const type,
                              RenderContext const& ctx) -> DiagnosticId {
    assert(type.value != 0 && type.value <= ir_.types.shapes_.size());
    auto const shape{ir_.types.shapes_[type.value - 1]};
    if (shape.form == CppTypeForm::closure) {
        return diagnostics
            .add<DiagnosticKind::an_unnamed_closure_type_must_be_named_through_its_owning>({});
    }

    if (shape.form == CppTypeForm::raw) {
        output += ir_.types.spelling(type);
    } else if (shape.form == CppTypeForm::named) {
        std::vector<StringId> components;
        for (auto const component :
             std::span{ir_.types.name_components_}.subspan(shape.parts.begin, shape.parts.count)) {
            components.push_back(component);
        }
        if (auto error{append_name(diagnostics, output, components, shape.origin)}; error.value) {
            return error;
        }

    } else if (shape.form == CppTypeForm::decltype_) {
        output += "decltype(";
        if (auto error{append_expr(diagnostics, output, shape.operand, ctx)}; error.value) {
            return error;
        }

        output += ')';
    } else if (shape.form == CppTypeForm::template_id) {
        if (auto error{append_expr(diagnostics, output, shape.operand, ctx)}; error.value) {
            return error;
        }

    } else if (shape.form == CppTypeForm::nested) {
        if (auto error{append_type(diagnostics, output, shape.owner, ctx)}; error.value) {
            return error;
        }

        output += "::";
        output += ir_.strings.view(shape.member);
    } else {
        for (auto const part :
             std::span{ir_.types.parts_}.subspan(shape.parts.begin, shape.parts.count)) {
            if (part.type.value != 0) {
                if (auto error{append_type(diagnostics, output, part.type, ctx)}; error.value) {
                    return error;
                }

            } else {
                output += ir_.strings.view(part.text);
            }
        }
    }
    return {};
}
auto CppRenderer::alias_scope(Diagnostics& diagnostics, SymbolBinding alias)
    -> ErrorOr<EnvironmentId> {
    using Result = ErrorOr<EnvironmentId>;

    auto const shape{ir_.types.shapes_[alias.aliased_type.value - 1]};
    if (shape.form != CppTypeForm::named) {
        return ioj::ok<Result>(EnvironmentId{});
    }
    auto const components{
        std::span{ir_.types.name_components_}.subspan(shape.parts.begin, shape.parts.count)};
    auto resolved_result{
        resolve_name(diagnostics, components, shape.origin, alias.declaring_scope)};
    if (!resolved_result) {
        return ioj::err<Result>(resolved_result.error());
    }
    auto const resolved{(*resolved_result)};
    if (resolved.prefix_size != components.size()) {
        return ioj::ok<Result>(EnvironmentId{});
    }
    if (resolved.symbol.aliased_type.value != 0) {
        return alias_scope(diagnostics, resolved.symbol);
    }
    return ioj::ok<Result>(resolved.symbol.introduced_scope);
}

auto CppRenderer::resolve_name(Diagnostics& diagnostics,
                               std::span<StringId const> components,
                               NameOrigin origin,
                               EnvironmentId environment) -> ErrorOr<ResolvedName> {
    using Result = ErrorOr<ResolvedName>;

    auto& environments{state_.environments};
    auto const start{origin == NameOrigin::global ? environments.global() : environment};
    auto const first{environments.lookup(start, components.first(1))};
    if (first.status != LookupStatus::found) {
        if (origin == NameOrigin::global) {
            auto reference_result{environments.reference(diagnostics, start, components)};
            if (!reference_result) {
                return ioj::err<Result>(reference_result.error());
            }
            return ioj::ok<Result>(ResolvedName{(*reference_result), components.size()});
        }
        return ioj::ok<Result>(ResolvedName{});
    }

    ResolvedName result{first.symbol, 1};
    auto const count{components.size()};
    while (result.prefix_size < count) {
        auto scope{result.symbol.introduced_scope};
        if (result.symbol.aliased_type.value != 0) {
            auto alias_scope_result{alias_scope(diagnostics, result.symbol)};
            if (!alias_scope_result) {
                return ioj::err<Result>(alias_scope_result.error());
            }
            scope = (*alias_scope_result);
        }
        if (scope.is_null()) {
            return ioj::ok<Result>(result);
        }
        auto const next{environments.lookup_local(scope, components[result.prefix_size])};
        if (next.status != LookupStatus::found) {
            if (origin == NameOrigin::global) {
                auto reference_result2{environments.reference(
                    diagnostics, scope, components.subspan(result.prefix_size))};
                if (!reference_result2) {
                    return ioj::err<Result>(reference_result2.error());
                }
                return ioj::ok<Result>(ResolvedName{(*reference_result2), count});
            }
            return ioj::ok<Result>(result);
        }
        result.symbol = next.symbol;
        ++result.prefix_size;
    }
    return ioj::ok<Result>(result);
}

auto CppRenderer::append_name(Diagnostics& diagnostics,
                              std::string& output,
                              std::span<StringId const> components,
                              NameOrigin origin) -> DiagnosticId {
    std::string canonical;
    for (auto const component : components) {
        if (!canonical.empty()) {
            canonical += "::";
        }
        canonical += ir_.strings.view(component);
    }
    auto target_result{resolve_name(diagnostics, components, origin, state_.current)};
    if (!target_result) {
        return target_result.error();
    }
    auto const target{(*target_result)};
    if (target.prefix_size == 0) {
        output += canonical;
        return {};
    }

    auto const count{components.size()};
    for (auto first{target.prefix_size - 1};; --first) {
        auto const candidate{components.subspan(first, target.prefix_size - first)};
        auto result_result{
            resolve_name(diagnostics, candidate, NameOrigin::enclosing, state_.current)};
        if (!result_result) {
            return result_result.error();
        }
        auto const result{(*result_result)};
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
    return {};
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
auto CppRenderer::collect_environment(Diagnostics& diagnostics,
                                      EnvironmentId environment,
                                      std::span<NodeId const> children,
                                      bool bindings_known) -> DiagnosticId {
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
        switch (node.kind()) {
            case NodeKind::namespace_: {
                std::string const name{ir_.strings.view(ir_.namespace_nodes_.name[i])};
                auto nested{environment};
                if (name.empty()) {
                    auto append_result{
                        environments.append(diagnostics, environment, EnvironmentKind::namespace_)};
                    if (!append_result) {
                        return append_result.error();
                    }
                    nested = (*append_result);
                } else {
                    for (auto const component : environment_detail::components(ir_.strings, name)) {
                        auto named_result{environments.named(
                            diagnostics, nested, EnvironmentKind::namespace_, component)};
                        if (!named_result) {
                            return named_result.error();
                        }
                        nested = (*named_result);
                    }
                }
                state.node_environments[RenderState::node_key(node, environment)] = nested;
                if (auto error{collect_environment(
                        diagnostics, nested, ir_.nodes(ir_.namespace_nodes_.children[i]))};
                    error.value) {
                    return error;
                }

                if (name.empty()) {
                    environments.import_symbols(environment, nested);
                }
                break;
            }
            case NodeKind::struct_: {
                auto const name{declaration_name(ir_.struct_nodes_.name[i])};
                auto nested{EnvironmentId{}};
                if (name.value == 0) {
                    environments.mark_unknown(environment);
                    auto append_result2{
                        environments.append(diagnostics, environment, EnvironmentKind::record)};
                    if (!append_result2) {
                        return append_result2.error();
                    }
                    nested = (*append_result2);
                    environments.mark_unknown(nested);
                } else {
                    auto named_result2{environments.named(
                        diagnostics, environment, EnvironmentKind::record, name, declaration)};
                    if (!named_result2) {
                        return named_result2.error();
                    }
                    nested = (*named_result2);
                    auto const symbol{environments.declare(environment, name, declaration, nested)};
                    environments.bind(nested, name, symbol);
                }
                state.node_environments[RenderState::node_key(node, environment)] = nested;
                collect_template_parameters(nested, ir_.struct_nodes_.template_declaration[i]);
                auto const known{ir_.scope_bindings_.contains(node.value)};
                if (auto error{collect_environment(
                        diagnostics, nested, ir_.nodes(ir_.struct_nodes_.children[i]), known)};
                    error.value) {
                    return error;
                }

                if (!known && ir_.struct_nodes_.bases[i].count != 0) {
                    environments.mark_unknown(nested);
                }
                if (known) {
                    for (auto const binding : ir_.scope_bindings_.at(node.value)) {
                        environments.declare(nested, binding, declaration);
                    }
                }
                break;
            }
            case NodeKind::enum_: {
                auto const name{ir_.strings.intern(ir_.strings.view(ir_.enum_nodes_.name[i]))};
                auto nested_result{environments.named(
                    diagnostics, environment, EnvironmentKind::record, name, declaration)};
                if (!nested_result) {
                    return nested_result.error();
                }
                auto const nested{(*nested_result)};
                auto const range{ir_.enum_nodes_.values[i]};
                for (auto const enumerator : ir::range_values(ir_.enumerator_references_, range)) {
                    environments.declare(
                        nested,
                        ir_.strings.intern(ir_.enumerators_.name[enumerator.value]),
                        declaration);
                }
                if (!ir_.enum_nodes_.scoped[i]) {
                    environments.import_symbols(environment, nested);
                }
                break;
            }
            case NodeKind::forward_declaration:
                declare_name(environment, ir_.forward_declaration_nodes_.name[i], declaration);
                break;
            case NodeKind::using_declaration:
                if (ir_.using_declaration_nodes_.name[i].value != 0) {
                    environments.declare(environment,
                                         ir_.using_declaration_nodes_.name[i],
                                         declaration,
                                         {},
                                         ir_.using_declaration_nodes_.type[i]);
                } else {
                    auto const type{ir_.using_declaration_nodes_.type[i]};
                    auto const shape{ir_.types.shapes_[type.value - 1]};
                    assert(shape.form == CppTypeForm::named && shape.parts.count > 1);
                    auto const components{std::span{ir_.types.name_components_}.subspan(
                        shape.parts.begin, shape.parts.count)};
                    auto resolve_name_result{resolve_name(diagnostics,
                                                          components.first(components.size() - 1),
                                                          shape.origin,
                                                          environment)};
                    if (!resolve_name_result) {
                        return resolve_name_result.error();
                    }
                    auto const qualifier{(*resolve_name_result)};
                    auto const inherited_constructor{
                        qualifier.prefix_size == components.size() - 1 &&
                        qualifier.symbol.aliased_type.value != 0 &&
                        components.back() == components[components.size() - 2]};
                    if (!inherited_constructor) {
                        auto target_result{
                            resolve_name(diagnostics, components, shape.origin, environment)};
                        if (!target_result) {
                            return target_result.error();
                        }
                        auto const target{(*target_result)};
                        if (target.prefix_size == components.size()) {
                            environments.bind(environment, components.back(), target.symbol);
                        } else {
                            add_name(components.back(), declaration);
                        }
                    }
                }
                break;
            case NodeKind::instance_member:
                add_name(ir_.instance_members_.name[i], declaration);
                break;
            case NodeKind::constexpr_member:
                add_name(ir_.constexpr_members_.name[i], declaration);
                break;
            case NodeKind::variable_declaration_stmt:
                if (ir_.variable_declaration_stmt_nodes_.template_declaration[i]) {
                    declare_name(
                        environment, ir_.variable_declaration_stmt_nodes_.name[i], declaration);
                }
                break;
            case NodeKind::function:
                if (!ir_.function_nodes_.owner[i]) {
                    declare_name(environment,
                                 ir_.get_view(ir_.function_nodes_.function[i]).name,
                                 CppDeclarationId{ir_.function_nodes_.function[i]});
                }
                break;
            case NodeKind::raw:
            case NodeKind::raw_lines:
                if (!bindings_known && !ir_.scope_bindings_.contains(node.value)) {
                    auto const text{node.kind() == NodeKind::raw
                                        ? ir_.strings.view(ir_.raw_nodes_.text[i])
                                        : std::string_view{}};
                    if ((!text.empty() && !text.starts_with("#include ")) ||
                        (node.kind() == NodeKind::raw && ir_.raw_nodes_.parts[i].count != 0) ||
                        node.kind() == NodeKind::raw_lines) {
                        environments.mark_unknown(environment);
                    }
                }
                break;
            default:
                break;
        }
        if (node.kind() != NodeKind::struct_) {
            if (auto const extra{ir_.scope_bindings_.find(node.value)};
                extra != ir_.scope_bindings_.end()) {
                for (auto const name : extra->second) {
                    add_name(name, declaration);
                }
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
    if (declaration.kind() == TemplateKind::authored_raw) {
        state.environments.mark_unknown(environment);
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
auto CppRenderer::block_environment(Diagnostics& diagnostics,
                                    std::span<NodeId const> children,
                                    EnvironmentKind kind) -> ErrorOr<EnvironmentId> {
    using Result = ErrorOr<EnvironmentId>;

    auto& state{state_};
    auto environment_result{state.environments.append(diagnostics, state.current, kind)};
    if (!environment_result) {
        return ioj::err<Result>(environment_result.error());
    }
    auto const environment{(*environment_result)};
    if (auto error{collect_environment(diagnostics, environment, children)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    return ioj::ok<Result>(environment);
}
auto CppRenderer::record_environment(Diagnostics& diagnostics, std::string_view owner)
    -> ErrorOr<EnvironmentId> {
    using Result = ErrorOr<EnvironmentId>;

    auto& state{state_};
    auto const name{environment_detail::untemplated(owner)};
    auto const components{environment_detail::components(ir_.strings, name)};
    auto const parent{name.starts_with("::") ? state.environments.global() : state.current};
    auto const found{state.environments.find_environment(parent, components)};
    if (!found.is_null()) {
        return ioj::ok<Result>(found);
    }

    auto unknown_result{
        state.environments.append(diagnostics, state.current, EnvironmentKind::record)};
    if (!unknown_result) {
        return ioj::err<Result>(unknown_result.error());
    }
    auto const unknown{(*unknown_result)};
    state.environments.mark_unknown(unknown);
    return ioj::ok<Result>(unknown);
}
auto CppRenderer::initialize_environments(Diagnostics& diagnostics,
                                          std::span<NodeId const> children) -> DiagnosticId {
    auto& state{state_};
    if (auto error{collect_environment(diagnostics, state.environments.global(), children)};
        error.value) {
        return error;
    }

    return {};
}
auto CppRenderer::type_symbol(Diagnostics& diagnostics, CppTypeId type, EnvironmentId environment)
    -> ErrorOr<SymbolBinding> {
    using Result = ErrorOr<SymbolBinding>;

    type = ir_.types.unqualified_type(type);
    if (type.value == 0) {
        return ioj::ok<Result>(SymbolBinding{});
    }
    auto const shape{ir_.types.shapes_[type.value - 1]};
    if (shape.form == CppTypeForm::named) {
        auto const components{
            std::span{ir_.types.name_components_}.subspan(shape.parts.begin, shape.parts.count)};
        auto resolved_result{resolve_name(diagnostics, components, shape.origin, environment)};
        if (!resolved_result) {
            return ioj::err<Result>(resolved_result.error());
        }
        auto const resolved{(*resolved_result)};
        if (resolved.prefix_size == components.size() && !resolved.symbol.flags.ambiguous()) {
            return ioj::ok<Result>(resolved.symbol);
        }
    } else if (shape.form == CppTypeForm::raw) {
        auto const name{ir_.types.spelling_id(type)};
        auto const found{state_.environments.lookup(environment, std::span{&name, 1})};
        if (found.status == LookupStatus::found) {
            return ioj::ok<Result>(found.symbol);
        }
    }
    return ioj::ok<Result>(SymbolBinding{});
}
auto CppRenderer::value_symbol(Diagnostics& diagnostics, Syntax value) -> ErrorOr<SymbolBinding> {
    using Result = ErrorOr<SymbolBinding>;

    if (value.kind() == SyntaxKind::expression) {
        auto const expression{value.expression()};
        if (expression.kind() == ExprKind::symbol_reference) {
            return value_symbol(diagnostics, ir_.symbol_references_[expression.index()]);
        }
    } else if (value.kind() == SyntaxKind::name) {
        auto const name{ir_.named_exprs_.spelling[value.index()]};
        auto const found{state_.environments.lookup(state_.current, std::span{&name, 1})};
        if (found.status == LookupStatus::found) {
            return ioj::ok<Result>(found.symbol);
        }
    } else if (value.kind() == SyntaxKind::scope_name) {
        auto type_symbol_result{
            type_symbol(diagnostics, ir_.scope_name_owners_[value.index()], state_.current)};
        if (!type_symbol_result) {
            return ioj::err<Result>(type_symbol_result.error());
        }
        auto const owner{(*type_symbol_result)};
        auto scope{owner.introduced_scope};
        if (owner.aliased_type.value) {
            auto alias_scope_result{alias_scope(diagnostics, owner)};
            if (!alias_scope_result) {
                return ioj::err<Result>(alias_scope_result.error());
            }
            scope = (*alias_scope_result);
        }
        if (!scope.is_null()) {
            auto const found{
                state_.environments.lookup_local(scope, ir_.scope_name_members_[value.index()])};
            if (found.status == LookupStatus::found) {
                return ioj::ok<Result>(found.symbol);
            }
        }
    }
    return ioj::ok<Result>(SymbolBinding{});
}
auto CppRenderer::declaration_destination(Diagnostics& diagnostics, SymbolBinding symbol)
    -> ErrorOr<TypeDestination> {

    CppTypeId type{};
    if (symbol.declaration.kind() == CppDeclarationKind::parameter) {
        type = ir_.get_view(FunctionParameterId{symbol.declaration.index()}).type;
    } else if (auto const node{symbol.declaration.node()}) {
        auto const index{node->index()};
        switch (node->kind()) {
            case NodeKind::variable_declaration_stmt:
                type = ir_.variable_declaration_stmt_nodes_.type[index];
                break;
            case NodeKind::instance_member:
                type = ir_.instance_members_.type[index];
                break;
            case NodeKind::constexpr_member:
                type = ir_.constexpr_members_.type[index];
                break;
            default:
                break;
        }
    }
    return destination_type(diagnostics, type, symbol.declaring_scope);
}
auto CppRenderer::destination_type(Diagnostics& diagnostics,
                                   CppTypeId type,
                                   EnvironmentId environment) -> ErrorOr<TypeDestination> {
    using Result = ErrorOr<TypeDestination>;

    type = ir_.types.unqualified_type(type);
    if (type.value == 0 || ir_.types.integer_type(type).is_valid()) {
        return ioj::ok<Result>(TypeDestination{type, environment});
    }
    auto symbol_result{type_symbol(diagnostics, type, environment)};
    if (!symbol_result) {
        return ioj::err<Result>(symbol_result.error());
    }
    auto const symbol{(*symbol_result)};
    if (symbol.aliased_type.value != 0) {
        return destination_type(diagnostics, symbol.aliased_type, symbol.declaring_scope);
    }
    return ioj::ok<Result>(TypeDestination{type, environment});
}
auto CppRenderer::value_destination(Diagnostics& diagnostics, Expr value)
    -> ErrorOr<TypeDestination> {
    using Result = ErrorOr<TypeDestination>;

    if (value.kind() == ExprKind::symbol_reference) {
        auto value_symbol_result{value_symbol(diagnostics, value)};
        if (!value_symbol_result) {
            return ioj::err<Result>(value_symbol_result.error());
        }
        auto declaration_destination_result{
            declaration_destination(diagnostics, (*value_symbol_result))};
        if (!declaration_destination_result) {
            return ioj::err<Result>(declaration_destination_result.error());
        }
        if (auto const type{(*declaration_destination_result)}; type.type.value != 0) {
            return ioj::ok<Result>(type);
        }
    } else if (value.kind() == ExprKind::subscript) {
        auto value_destination_result{
            value_destination(diagnostics, ir_.subscript_exprs_.object[value.index()])};
        if (!value_destination_result) {
            return ioj::err<Result>(value_destination_result.error());
        }
        auto const object_type{(*value_destination_result)};
        if (object_type.type.value != 0) {
            return destination_type(
                diagnostics,
                ir_.types.shapes_[object_type.type.value - 1].initializer_element_type,
                object_type.scope);
        }
    }
    return destination_type(diagnostics, ir_.expression_type(value), state_.current);
}

/* **************************************** */
// Expressions and declarations
/* **************************************** */
auto CppRenderer::expression(Diagnostics& diagnostics, Expr expr, RenderContext const& ctx)
    -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    std::string output;
    if (auto error{append_expr(diagnostics, output, expr, ctx)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    return ioj::ok<Result>(std::move(output));
}
auto CppRenderer::expr_precedence(Expr expr) -> int {
    switch (expr.kind()) {
        case ExprKind::raw:
        case ExprKind::conditional:
            return 0;
        case ExprKind::binary:
            return expr_detail::binary_precedence(ir_.binary_exprs_.operation[expr.index()]);
        case ExprKind::sizeof_type:
        case ExprKind::unary:
            return 11;
        default:
            return 12;
    }
}
namespace {
auto integer_maximum(IntegerType type) -> std::uint64_t {
    auto const value_bits{bit_count(type.width()) - type.is_signed()};
    return value_bits == 64 ? std::numeric_limits<std::uint64_t>::max()
                            : (std::uint64_t{1} << value_bits) - 1;
}

auto integer_contains(IntegerType type, SignedMagnitude value) -> bool {
    if (!type.is_valid()) {
        return false;
    }
    auto const maximum{integer_maximum(type)};
    return value.negative ? type.is_signed() && value.magnitude <= maximum + 1
                          : value.magnitude <= maximum;
}

auto promoted_integer_type(IntegerType type) -> IntegerType {
    return type.width() < IntegerWidth::bits_32 ? IntegerType{IntegerWidth::bits_32, true} : type;
}
}

auto CppRenderer::brace_integer_type(Diagnostics& diagnostics, CppTypeId type, EnvironmentId scope)
    -> ErrorOr<IntegerType> {
    using Result = ErrorOr<IntegerType>;

    auto const shape{ir_.types.shapes_[type.value - 1]};
    if (shape.unqualified_type.value != 0) {
        return ioj::ok<Result>(IntegerType{});
    }
    if (auto const integer{ir_.types.integer_type(type)}; integer.is_valid()) {
        return ioj::ok<Result>(integer);
    }
    auto symbol_result{type_symbol(diagnostics, type, scope)};
    if (!symbol_result) {
        return ioj::err<Result>(symbol_result.error());
    }
    auto const symbol{(*symbol_result)};
    if (symbol.aliased_type.value != 0) {
        return brace_integer_type(diagnostics, symbol.aliased_type, symbol.declaring_scope);
    }
    return ioj::ok<Result>(IntegerType{});
}
auto CppRenderer::integer_constant(Expr const value) const -> std::optional<IntegerConstant> {
    auto constant = [&](auto const number) -> IntegerConstant {
        return {SignedMagnitude{number}, ir_.types.integer_type(ir_.expression_type(value))};
    };
    auto const index{value.index()};
    switch (value.kind()) {
        case ExprKind::i8_literal:
            return constant(ir_.numeric_literal_exprs_.i8[index]);
        case ExprKind::i16_literal:
            return constant(ir_.numeric_literal_exprs_.i16[index]);
        case ExprKind::i32_literal:
            return constant(ir_.numeric_literal_exprs_.i32[index]);
        case ExprKind::i64_literal:
            return constant(ir_.numeric_literal_exprs_.i64[index]);
        case ExprKind::u8_literal:
            return constant(ir_.numeric_literal_exprs_.u8[index]);
        case ExprKind::u16_literal:
            return constant(ir_.numeric_literal_exprs_.u16[index]);
        case ExprKind::u32_literal:
            return constant(ir_.numeric_literal_exprs_.u32[index]);
        case ExprKind::u64_literal:
            return constant(ir_.numeric_literal_exprs_.u64[index]);
        case ExprKind::parenthesized:
            return integer_constant(ir_.parenthesized_exprs_.operand[index]);
        case ExprKind::unary: {
            auto const operand{ir_.unary_exprs_.operand[index]};
            if (ir_.unary_exprs_.operation[index] != UnaryOperator::negate ||
                operand.kind() != SyntaxKind::expression) {
                return std::nullopt;
            }
            auto result{integer_constant(operand.expression())};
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
        case ExprKind::binary: {
            // Recognize the signed-minimum encoding without folding arbitrary arithmetic.
            if (ir_.binary_exprs_.operation[index] != BinaryOperator::subtract) {
                return std::nullopt;
            }
            auto result{integer_constant(ir_.binary_exprs_.left[index])};
            auto const right{integer_constant(ir_.binary_exprs_.right[index])};
            if (!result || !right || !result->number.negative || !result->type.is_signed() ||
                result->number.magnitude != integer_maximum(result->type) ||
                right->number.negative || right->number.magnitude != 1 ||
                right->type != IntegerType{IntegerWidth::bits_32, true}) {
                return std::nullopt;
            }
            ++result->number.magnitude;
            return result;
        }
        default:
            return std::nullopt;
    }
}
auto CppRenderer::is_numeric_initializer(Syntax const value) const -> bool {
    if (value.kind() != SyntaxKind::expression) {
        return false;
    }

    auto const expr{value.expression()};
    auto const index{expr.index()};
    switch (expr.kind()) {
        case ExprKind::literal: {
            auto const type{ir_.expression_type(expr)};
            return type == ir_.types.std.f32 || type == ir_.types.std.f64 ||
                   ir_.types.integer_type(type).is_valid();
        }
        case ExprKind::f32_literal:
        case ExprKind::f64_literal:
            return true;
        case ExprKind::parenthesized:
            return is_numeric_initializer(ir_.parenthesized_exprs_.operand[index]);
        case ExprKind::unary:
            return ir_.unary_exprs_.operation[index] == UnaryOperator::negate &&
                   is_numeric_initializer(ir_.unary_exprs_.operand[index]);
        default:
            return integer_constant(expr).has_value();
    }
}
auto CppRenderer::append_integer_constant(Diagnostics& diagnostics,
                                          std::string& output,
                                          IntegerConstant const value,
                                          IntegerEmission const emission,
                                          TypeDestination const destination,
                                          RenderContext const& ctx) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    auto resolved_result{destination_type(diagnostics, destination.type, destination.scope)};
    if (!resolved_result) {
        return ioj::err<Result>(resolved_result.error());
    }
    auto const resolved{(*resolved_result)};
    auto const fits{integer_contains(ir_.types.integer_type(resolved.type), value.number)};
    if (emission == IntegerEmission::initializer && !fits) {
        return ioj::ok<Result>(false);
    }

    auto const preserve_type{emission == IntegerEmission::preserve_type || !fits};
    bool const small{preserve_type && value.type.width() < IntegerWidth::bits_32};
    bool const conversion{emission == IntegerEmission::conversion};
    bool braces{};
    if (conversion) {
        auto brace_integer_type_result{
            brace_integer_type(diagnostics, destination.type, destination.scope)};
        if (!brace_integer_type_result) {
            return ioj::err<Result>(brace_integer_type_result.error());
        }
        braces = integer_contains((*brace_integer_type_result), value.number) &&
                 ir_.types.spelling(destination.type).find_first_of(" \t\r\n*&") ==
                     std::string_view::npos;
    }
    if (conversion) {
        if (!braces) {
            output += "static_cast<";
        }
        if (auto error{append_type(diagnostics, output, destination.type, ctx)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        output += braces ? "{" : ">(";
    }
    if (small) {
        auto const& types{ir_.types.std};
        auto const type{value.type.is_signed()
                            ? (value.type.width() == IntegerWidth::bits_8 ? types.i8 : types.i16)
                            : (value.type.width() == IntegerWidth::bits_8 ? types.u8 : types.u16)};
        if (auto error{append_type(diagnostics, output, type, ctx)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        output += '{';
    }

    std::string_view suffix;
    if (preserve_type && !small) {
        if (value.type.width() == IntegerWidth::bits_64) {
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
    } else if (!value.number.negative &&
               value.number.magnitude > std::numeric_limits<std::int64_t>::max()) {
        suffix = "ULL";
    }

    bool const signed_minimum{value.number.negative &&
                              value.type.width() >= IntegerWidth::bits_32 &&
                              value.number.magnitude == integer_maximum(value.type) + 1 &&
                              (preserve_type || value.type.width() == IntegerWidth::bits_64)};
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
    return ioj::ok<Result>(true);
}
auto CppRenderer::append_conditional_initializer(Diagnostics& diagnostics,
                                                 std::string& output,
                                                 Expr value,
                                                 CppTypeId destination,
                                                 RenderContext const& ctx,
                                                 int minimum) -> ErrorOr<bool> {
    using Result = ErrorOr<bool>;

    if (value.kind() == ExprKind::parenthesized) {
        return append_conditional_initializer(diagnostics,
                                              output,
                                              ir_.parenthesized_exprs_.operand[value.index()],
                                              destination,
                                              ctx,
                                              minimum);
    }
    if (value.kind() != ExprKind::conditional) {
        return ioj::ok<Result>(false);
    }
    auto const index{value.index()};
    auto when_true{integer_constant(ir_.conditional_exprs_.when_true[index])};
    auto when_false{integer_constant(ir_.conditional_exprs_.when_false[index])};
    if (!when_true || !when_false) {
        return ioj::ok<Result>(false);
    }

    auto const left{promoted_integer_type(when_true->type)};
    auto const right{promoted_integer_type(when_false->type)};
    auto const common{left.width() > right.width() ? left
                      : right.width() > left.width()
                          ? right
                          : IntegerType{left.width(), left.is_signed() && right.is_signed()}};
    auto convert = [&](IntegerConstant& constant) {
        if (!common.is_signed() && constant.number.negative) {
            constant.number.magnitude =
                (std::uint64_t{0} - constant.number.magnitude) & integer_maximum(common);
            constant.number.negative = false;
        }
        constant.type = common;
    };
    convert(*when_true);
    convert(*when_false);
    auto const type{ir_.types.integer_type(destination)};
    if (!integer_contains(type, when_true->number) || !integer_contains(type, when_false->number)) {
        return ioj::ok<Result>(false);
    }

    // Apply the original common type before shortening either branch.
    if (minimum > 0) {
        output += '(';
    }
    if (auto error{
            append_expr(diagnostics, output, ir_.conditional_exprs_.condition[index], ctx, 1)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    output += " ? ";
    auto append_integer_constant_result{append_integer_constant(diagnostics,
                                                                output,
                                                                *when_true,
                                                                IntegerEmission::initializer,
                                                                {destination, state_.current},
                                                                ctx)};
    if (!append_integer_constant_result) {
        return ioj::err<Result>(append_integer_constant_result.error());
    }

    output += " : ";
    auto append_integer_constant_result2{append_integer_constant(diagnostics,
                                                                 output,
                                                                 *when_false,
                                                                 IntegerEmission::initializer,
                                                                 {destination, state_.current},
                                                                 ctx)};
    if (!append_integer_constant_result2) {
        return ioj::err<Result>(append_integer_constant_result2.error());
    }

    if (minimum > 0) {
        output += ')';
    }
    return ioj::ok<Result>(true);
}
auto CppRenderer::call_destinations(Diagnostics& diagnostics, Syntax callee, ir::Range arguments)
    -> ErrorOr<std::vector<TypeDestination>> {
    using Result = ErrorOr<std::vector<TypeDestination>>;

    auto symbol_result{value_symbol(diagnostics, callee)};
    if (!symbol_result) {
        return ioj::err<Result>(symbol_result.error());
    }
    auto const symbol{(*symbol_result)};
    if (symbol.flags.ambiguous() || symbol.flags.overloaded() ||
        symbol.declaration.kind() != CppDeclarationKind::function) {
        return ioj::ok<Result>(std::vector<TypeDestination>{});
    }
    auto const function{ir_.get_view(FunctionId{symbol.declaration.index()})};
    if (function.template_declaration || arguments.count > function.parameters.size()) {
        return ioj::ok<Result>(std::vector<TypeDestination>{});
    }
    // Integer arguments cannot introduce additional candidates through ADL.
    for (auto const argument : ir_.exprs(arguments)) {
        if (argument.kind() != SyntaxKind::expression) {
            return ioj::ok<Result>(std::vector<TypeDestination>{});
        }
        if (!integer_constant(argument.expression())) {
            auto value_destination_result{value_destination(diagnostics, argument.expression())};
            if (!value_destination_result) {
                return ioj::err<Result>(value_destination_result.error());
            }
            if (!ir_.types.integer_type((*value_destination_result).type).is_valid()) {
                return ioj::ok<Result>(std::vector<TypeDestination>{});
            }
        }
    }
    std::vector<TypeDestination> destinations;
    destinations.reserve(function.parameters.size());
    for (auto const parameter : function.parameters) {
        auto destination_type_result{
            destination_type(diagnostics, ir_.get_view(parameter).type, symbol.declaring_scope)};
        if (!destination_type_result) {
            return ioj::err<Result>(destination_type_result.error());
        }
        auto const type{(*destination_type_result)};
        destinations.push_back(type);
    }
    return ioj::ok<Result>(std::move(destinations));
}
auto CppRenderer::aggregate_members(Diagnostics& diagnostics, TypeDestination type)
    -> ErrorOr<std::vector<SymbolBinding>> {
    using Result = ErrorOr<std::vector<SymbolBinding>>;

    auto symbol_result{type_symbol(diagnostics, type.type, type.scope)};
    if (!symbol_result) {
        return ioj::err<Result>(symbol_result.error());
    }
    auto symbol{(*symbol_result)};
    while (symbol.aliased_type.value != 0) {
        auto type_symbol_result{
            type_symbol(diagnostics, symbol.aliased_type, symbol.declaring_scope)};
        if (!type_symbol_result) {
            return ioj::err<Result>(type_symbol_result.error());
        }
        symbol = (*type_symbol_result);
    }
    auto const node{symbol.declaration.node()};
    if (!node || node->kind() != NodeKind::struct_) {
        return ioj::ok<Result>(std::vector<SymbolBinding>{});
    }
    auto const index{node->index()};
    if (ir_.struct_nodes_.bases[index].count != 0 ||
        ir_.struct_nodes_.template_declaration[index]) {
        return ioj::ok<Result>(std::vector<SymbolBinding>{});
    }
    bool public_members{ir_.struct_nodes_.record_kind[index] == lispb::LanguageKeyword::struct_};
    std::vector<SymbolBinding> members;
    for (auto const child : ir_.nodes(ir_.struct_nodes_.children[index])) {
        switch (child.kind()) {
            case NodeKind::instance_member:
                if (!public_members) {
                    return ioj::ok<Result>(std::vector<SymbolBinding>{});
                }
                members.push_back({.declaration = CppDeclarationId{child},
                                   .declaring_scope = symbol.introduced_scope});
                break;
            case NodeKind::access_specifier:
                public_members = ir_.access_specifier_nodes_.access[child.index()] ==
                                 lispb::LanguageKeyword::public_;
                break;
            case NodeKind::using_declaration:
            case NodeKind::constexpr_member:
            case NodeKind::line_comment:
            case NodeKind::new_lines:
            case NodeKind::static_assert_:
                break;
            default:
                return ioj::ok<Result>(std::vector<SymbolBinding>{});
        }
    }
    return ioj::ok<Result>(std::move(members));
}
auto CppRenderer::append_initializer(Diagnostics& diagnostics,
                                     std::string& output,
                                     Syntax const value,
                                     CppTypeId const destination,
                                     RenderContext const& ctx,
                                     int const minimum) -> DiagnosticId {
    if (auto error{append_initializer(diagnostics,
                                      output,
                                      value,
                                      TypeDestination{destination, state_.current},
                                      ctx,
                                      minimum)};
        error.value) {
        return error;
    }

    return {};
}
auto CppRenderer::append_initializer(Diagnostics& diagnostics,
                                     std::string& output,
                                     Syntax const value,
                                     TypeDestination destination,
                                     RenderContext const& ctx,
                                     int const minimum) -> DiagnosticId {
    auto destination_type_result{
        destination_type(diagnostics, destination.type, destination.scope)};
    if (!destination_type_result) {
        return destination_type_result.error();
    }
    destination = (*destination_type_result);
    if (value.kind() == SyntaxKind::expression) {
        if (auto const constant{integer_constant(value.expression())}; constant) {
            auto append_integer_constant_result{append_integer_constant(
                diagnostics, output, *constant, IntegerEmission::initializer, destination, ctx)};
            if (!append_integer_constant_result) {
                return append_integer_constant_result.error();
            }
            if ((*append_integer_constant_result)) {
                return {};
            }
        }
        auto append_conditional_initializer_result{append_conditional_initializer(
            diagnostics, output, value.expression(), destination.type, ctx, minimum)};
        if (!append_conditional_initializer_result) {
            return append_conditional_initializer_result.error();
        }
        if ((*append_conditional_initializer_result)) {
            return {};
        }
    }
    if (value.kind() == SyntaxKind::initializer_list) {
        if (auto error{append_initializer_list(diagnostics,
                                               output,
                                               ir_.initializer_exprs_.elements[value.index()],
                                               destination,
                                               ctx)};
            error.value) {
            return error;
        }

        return {};
    }
    if (auto error{append_expr(diagnostics, output, value, ctx, minimum)}; error.value) {
        return error;
    }

    return {};
}
auto CppRenderer::append_initializer_list(Diagnostics& diagnostics,
                                          std::string& output,
                                          ir::Range const elements,
                                          TypeDestination destination,
                                          RenderContext const& ctx,
                                          bool const followed_by_semicolon) -> DiagnosticId {
    auto const values{ir_.exprs(elements)};
    auto destination_type_result{
        destination_type(diagnostics, destination.type, destination.scope)};
    if (!destination_type_result) {
        return destination_type_result.error();
    }
    destination = (*destination_type_result);
    auto element_type{destination};
    if (element_type.type.value != 0) {
        if (auto const type{
                ir_.types.shapes_[element_type.type.value - 1].initializer_element_type};
            type.value != 0) {
            auto destination_type_result2{destination_type(diagnostics, type, destination.scope)};
            if (!destination_type_result2) {
                return destination_type_result2.error();
            }
            element_type = (*destination_type_result2);
        }
    }
    auto members_result{aggregate_members(diagnostics, destination)};
    if (!members_result) {
        return members_result.error();
    }
    auto const members{(*std::move(members_result))};
    // Brace elision can consume several values for one non-scalar member.
    bool positional_members_known{true};
    for (auto member : members) {
        auto declaration_destination_result{declaration_destination(diagnostics, member)};
        if (!declaration_destination_result) {
            return declaration_destination_result.error();
        }
        if (!ir_.types.integer_type((*declaration_destination_result).type).is_valid()) {
            positional_members_known = false;
            break;
        }
    }
    auto append_element = [&](std::size_t member_index,
                              RenderContext const& element_ctx) -> DiagnosticId {
        auto const element{values[member_index]};
        auto type{element_type};
        auto value{element};
        if (element.kind() == SyntaxKind::designated_initializer && !members.empty()) {
            auto const name{ir_.designated_initializers_.member[element.index()]};
            auto const member{std::ranges::find_if(members, [&](SymbolBinding candidate) {
                return ir_.instance_members_.name[candidate.declaration.index()] == name;
            })};
            type = {};
            if (member != members.end()) {
                auto declaration_destination_result{declaration_destination(diagnostics, *member)};
                if (!declaration_destination_result) {
                    return declaration_destination_result.error();
                }
                type = (*declaration_destination_result);
            }
            value = ir_.designated_initializers_.value[element.index()];
            output += '.';
            output += ir_.strings.view(name);
            output += " = ";
        } else if (positional_members_known && member_index < members.size()) {
            auto declaration_destination_result2{
                declaration_destination(diagnostics, members[member_index])};
            if (!declaration_destination_result2) {
                return declaration_destination_result2.error();
            }
            type = (*declaration_destination_result2);
        }
        if (!members.empty() && !positional_members_known &&
            element.kind() != SyntaxKind::designated_initializer) {
            type = {};
        }
        if (auto error{append_initializer(diagnostics, output, value, type, element_ctx, 1)};
            error.value) {
            return error;
        }

        return {};
    };

    if (auto error{append_braced_list(
            diagnostics, output, values, ctx, followed_by_semicolon, append_element)};
        error.value) {
        return error;
    }

    return {};
}
auto CppRenderer::append_wrapped_initializer(Diagnostics& diagnostics,
                                             std::string& output,
                                             Syntax value,
                                             TypeDestination destination,
                                             RenderContext const& ctx,
                                             bool followed_by_semicolon) -> DiagnosticId {
    // Authored C++ can supply the entire contents of the braces, including a final comma.
    if (value.kind() == SyntaxKind::authored_fragment) {
        output += '{';
        if (auto error{append_expr(diagnostics, output, value, ctx)}; error.value) {
            return error;
        }

        output += '}';
        return {};
    }

    auto append_single = [&](std::size_t, RenderContext const& element_ctx) -> DiagnosticId {
        if (auto error{append_initializer(diagnostics, output, value, destination, element_ctx)};
            error.value) {
            return error;
        }

        return {};
    };
    if (auto error{append_braced_list(
            diagnostics, output, std::span{&value, 1}, ctx, followed_by_semicolon, append_single)};
        error.value) {
        return error;
    }

    return {};
}
auto CppRenderer::append_braced_list(Diagnostics& diagnostics,
                                     std::string& output,
                                     std::span<Syntax const> const values,
                                     RenderContext const& ctx,
                                     bool const followed_by_semicolon,
                                     auto append_element) -> DiagnosticId {
    output += '{';
    auto const count{values.size()};
    if (count == 0) {
        output += '}';
        return {};
    }

    constexpr std::size_t column_limit{100};
    auto const list_begin{output.size()};
    auto const line_begin{output.rfind('\n') + 1};
    auto const fixed_width{list_begin - line_begin + 1 + followed_by_semicolon};
    auto const element_ctx{ctx.indent()};
    auto const numeric{count > 1 && std::ranges::all_of(values, [this](Syntax value) {
                           return is_numeric_initializer(value);
                       })};
    auto row_begin{list_begin};
    std::string compact;
    bool fits{true};

    // Render each element once at its expanded indentation so nested lists fit their own lines.
    for (std::size_t index{}; index < count; ++index) {
        auto const separator{output.size()};
        output += '\n';
        append_indent(output, element_ctx);
        auto const begin{output.size()};
        if (auto error{append_element(index, element_ctx)}; error.value) {
            return error;
        }

        auto const text{std::string_view{output}.substr(begin)};
        if (fits) {
            if (index != 0) {
                compact += ", ";
            }
            fits = !text.contains('\n') &&
                   (count == 1 || fixed_width + compact.size() + text.size() <= column_limit);
            if (fits) {
                compact += text;
            }
        }

        auto const comma{!numeric || index + 1 < count};
        if (numeric && index != 0 &&
            separator - row_begin + 1 + text.size() + comma <= column_limit) {
            output.replace(separator, begin - separator, 1, ' ');
        } else {
            row_begin = separator + 1;
        }
        if (comma) {
            output += ',';
        }
    }

    if (fits) {
        output.resize(list_begin);
        output += compact;
    } else {
        output += '\n';
        append_indent(output, ctx);
    }
    output += '}';
    return {};
}
auto CppRenderer::append_expr(Diagnostics& diagnostics,
                              std::string& output,
                              Expr expr,
                              RenderContext const& ctx,
                              int minimum,
                              bool equal) -> DiagnosticId {
    auto const index{expr.index()};
    auto const precedence{expr_precedence(expr)};
    auto const parenthesize{precedence < minimum || (equal && precedence == minimum)};
    if (parenthesize) {
        output += '(';
    }
    auto append_arguments = [&](ir::Range range) -> DiagnosticId {
        bool first{true};
        for (auto const argument : ir_.exprs(range)) {
            if (!first) {
                output += ", ";
            }
            if (auto error{append_expr(diagnostics, output, argument, ctx, 1)}; error.value) {
                return error;
            }

            first = false;
        }
        return {};
    };
    switch (expr.kind()) {
        case ExprKind::parenthesized:
            output += '(';
            if (auto error{
                    append_expr(diagnostics, output, ir_.parenthesized_exprs_.operand[index], ctx)};
                error.value) {
                return error;
            }

            output += ')';
            break;
        case ExprKind::literal:
            output += ir_.strings.view(ir_.literal_exprs_.spelling[index]);
            break;
        case ExprKind::boolean_literal:
            output += index != 0 ? "true" : "false";
            break;
        case ExprKind::i8_literal:
        case ExprKind::i16_literal:
        case ExprKind::i32_literal:
        case ExprKind::i64_literal:
        case ExprKind::u8_literal:
        case ExprKind::u16_literal:
        case ExprKind::u32_literal:
        case ExprKind::u64_literal:
            auto append_integer_constant_result{
                append_integer_constant(diagnostics,
                                        output,
                                        *integer_constant(expr),
                                        IntegerEmission::preserve_type,
                                        {},
                                        ctx)};
            if (!append_integer_constant_result) {
                return append_integer_constant_result.error();
            }

            break;
        case ExprKind::f32_literal:
            expr_detail::append_floating_literal(output, ir_.numeric_literal_exprs_.f32[index]);
            break;
        case ExprKind::f64_literal:
            expr_detail::append_floating_literal(output, ir_.numeric_literal_exprs_.f64[index]);
            break;
        case ExprKind::string_literal:
            output += '"';
            append_escaped_cpp_string(output, ir_.strings.view(ir_.string_literal_exprs_[index]));
            output += '"';
            break;
        case ExprKind::raw:
            output += ir_.strings.view(ir_.raw_exprs_.text[index]);
            break;
        case ExprKind::call: {
            if (auto error{
                    append_expr(diagnostics, output, ir_.call_exprs_.callee[index], ctx, 12)};
                error.value) {
                return error;
            }

            output += '(';
            auto const arguments{ir_.call_exprs_.arguments[index]};
            auto destinations_result{
                call_destinations(diagnostics, ir_.call_exprs_.callee[index], arguments)};
            if (!destinations_result) {
                return destinations_result.error();
            }
            auto const destinations{(*std::move(destinations_result))};
            std::size_t argument_index{};
            for (auto const argument : ir_.exprs(arguments)) {
                if (argument_index != 0) {
                    output += ", ";
                }
                auto const type{argument_index < destinations.size() ? destinations[argument_index]
                                                                     : TypeDestination{}};
                if (auto error{append_initializer(diagnostics, output, argument, type, ctx, 1)};
                    error.value) {
                    return error;
                }

                ++argument_index;
            }
            output += ')';
            break;
        }
        case ExprKind::member_access:
            if (auto error{
                    append_expr(diagnostics, output, ir_.member_exprs_.object[index], ctx, 12)};
                error.value) {
                return error;
            }

            output += ir_.member_exprs_.through_pointer[index] ? "->" : ".";
            output += ir_.strings.view(ir_.member_exprs_.member[index]);
            break;
        case ExprKind::subscript:
            if (auto error{
                    append_expr(diagnostics, output, ir_.subscript_exprs_.object[index], ctx, 12)};
                error.value) {
                return error;
            }

            output += '[';
            if (auto error{
                    append_expr(diagnostics, output, ir_.subscript_exprs_.index[index], ctx, 1)};
                error.value) {
                return error;
            }

            output += ']';
            break;
        case ExprKind::binary: {
            auto const operation{ir_.binary_exprs_.operation[index]};
            auto append_operand = [&](Expr operand, bool right) -> DiagnosticId {
                auto const conjunction{
                    operation == BinaryOperator::logical_or && operand.kind() == ExprKind::binary &&
                    ir_.binary_exprs_.operation[operand.index()] == BinaryOperator::logical_and};
                if (auto error{append_expr(diagnostics,
                                           output,
                                           operand,
                                           ctx,
                                           conjunction ? expr_precedence(operand) : precedence,
                                           right || conjunction)};
                    error.value) {
                    return error;
                }

                return {};
            };
            if (auto error{append_operand(ir_.binary_exprs_.left[index], false)}; error.value) {
                return error;
            }

            output += ' ';
            output += to_serialized_string(operation);
            output += ' ';
            if (ir_.binary_exprs_.line_break_after[index]) {
                output.pop_back();
                output += "\n    ";
            }
            if (auto error{append_operand(ir_.binary_exprs_.right[index], true)}; error.value) {
                return error;
            }

            break;
        }
        case ExprKind::unary: {
            auto const operation{ir_.unary_exprs_.operation[index]};
            auto const operand{ir_.unary_exprs_.operand[index]};
            output += to_serialized_string(operation);
            if (auto error{append_expr(diagnostics, output, operand, ctx, 11, true)}; error.value) {
                return error;
            }

            break;
        }
        case ExprKind::static_cast_: {
            auto const target{ir_.cast_exprs_.type[index]};
            auto const operand{ir_.cast_exprs_.operand[index]};
            if (auto const constant{integer_constant(operand)}) {
                auto append_integer_constant_result2{
                    append_integer_constant(diagnostics,
                                            output,
                                            *constant,
                                            IntegerEmission::conversion,
                                            {target, state_.current},
                                            ctx)};
                if (!append_integer_constant_result2) {
                    return append_integer_constant_result2.error();
                }

                break;
            }
            output += "static_cast<";
            if (auto error{append_type(diagnostics, output, target, ctx)}; error.value) {
                return error;
            }

            output += ">(";
            if (auto error{append_initializer(diagnostics, output, operand, target, ctx, 1)};
                error.value) {
                return error;
            }

            output += ')';
            break;
        }
        case ExprKind::conditional:
            if (auto error{append_expr(
                    diagnostics, output, ir_.conditional_exprs_.condition[index], ctx, 1)};
                error.value) {
                return error;
            }

            output += " ? ";
            if (auto error{
                    append_expr(diagnostics, output, ir_.conditional_exprs_.when_true[index], ctx)};
                error.value) {
                return error;
            }

            output += " : ";
            if (auto error{append_expr(
                    diagnostics, output, ir_.conditional_exprs_.when_false[index], ctx)};
                error.value) {
                return error;
            }

            break;
        case ExprKind::sizeof_type:
            output += "sizeof(";
            if (auto error{append_type(diagnostics, output, ir_.sizeof_exprs_.type[index], ctx)};
                error.value) {
                return error;
            }

            output += ')';
            break;
        case ExprKind::initializer_list:
            if (auto const type{ir_.initializer_exprs_.type[index]}) {
                if (auto error{append_type(diagnostics, output, *type, ctx)}; error.value) {
                    return error;
                }
            }
            if (auto error{append_initializer_list(
                    diagnostics,
                    output,
                    ir_.initializer_exprs_.elements[index],
                    {ir_.initializer_exprs_.type[index].value_or(CppTypeId{}), state_.current},
                    ctx)};
                error.value) {
                return error;
            }

            break;
        case ExprKind::lambda: {
            output += '[';
            if (auto error{append_arguments(ir_.lambda_exprs_.captures[index])}; error.value) {
                return error;
            }

            output += ']';
            auto guard_result{
                state_.environments.append(diagnostics, state_.current, EnvironmentKind::function)};
            if (!guard_result) {
                return guard_result.error();
            }
            EnvironmentGuard const guard{state_.current, (*guard_result)};
            if (auto const declaration{ir_.lambda_exprs_.template_declaration[index]}) {
                if (auto error{append_template(diagnostics, output, declaration, ctx, false)};
                    error.value) {
                    return error;
                }
            }
            if (auto error{append_parameters(diagnostics,
                                             output,
                                             ir::range_values(ir_.parameter_references_,
                                                              ir_.lambda_exprs_.parameters[index]),
                                             ctx,
                                             true)};
                error.value) {
                return error;
            }

            auto const body{ir_.nodes(ir_.lambda_exprs_.body[index])};
            auto block_environment_result{block_environment(diagnostics, body)};
            if (!block_environment_result) {
                return block_environment_result.error();
            }
            state_.current = (*block_environment_result);
            output += " {";
            if (!body.empty()) {
                output += '\n';
                auto body_context{ctx.indent()};
                body_context.return_destination = {};
                if (auto error{append_nodes(diagnostics, output, body, body_context, 1)};
                    error.value) {
                    return error;
                }

                output += '\n';
                append_indent(output, ctx);
            }
            output += '}';
            break;
        }
        case ExprKind::symbol_reference:
            if (auto error{append_expr(diagnostics, output, ir_.symbol_references_[index], ctx)};
                error.value) {
                return error;
            }

            break;
        case ExprKind::invalid:
            std::unreachable();
    }
    if (parenthesize) {
        output += ')';
    }
    return {};
}
auto CppRenderer::append_template(Diagnostics& diagnostics,
                                  std::string& output,
                                  TemplateId declaration,
                                  RenderContext const& ctx,
                                  bool keyword) -> DiagnosticId {
    assert(declaration);
    auto const row{declaration.index()};
    output += keyword ? "template <" : "<";
    if (declaration.kind() == TemplateKind::authored_raw) {
        output += ir_.strings.view(ir_.templates_.authored_text[row]);
        state_.environments.mark_unknown(state_.current);
    } else if (declaration.kind() == TemplateKind::parameters) {
        auto const range{ir_.templates_.parameters[row]};
        auto const end{range.begin + range.count};
        for (auto position{range.begin}; position < end; ++position) {
            if (position != range.begin) {
                output += ", ";
            }
            auto const parameter{ir_.template_parameter_references_[position]};
            auto const index{parameter.index()};
            switch (parameter.kind()) {
                case TemplateParameterKind::type: {
                    output += "typename";
                    if (ir_.type_template_parameters_.pack[index]) {
                        output += "...";
                    }
                    auto const name{ir_.type_template_parameters_.name[index]};
                    if (name.value != 0) {
                        output += ' ';
                        output += ir_.strings.view(name);
                    }
                    auto const default_type{ir_.type_template_parameters_.default_type[index]};
                    if (default_type.value != 0) {
                        output += " = ";
                        if (auto error{append_type(diagnostics, output, default_type, ctx)};
                            error.value) {
                            return error;
                        }
                    }
                    break;
                }
                case TemplateParameterKind::value: {
                    if (auto error{append_type(
                            diagnostics, output, ir_.value_template_parameters_.type[index], ctx)};
                        error.value) {
                        return error;
                    }

                    if (ir_.value_template_parameters_.pack[index]) {
                        output += "...";
                    }
                    auto const name{ir_.value_template_parameters_.name[index]};
                    if (name.value != 0) {
                        output += ' ';
                        output += ir_.strings.view(name);
                    }
                    if (auto const value{ir_.value_template_parameters_.default_value[index]}) {
                        output += " = ";
                        if (auto error{
                                append_initializer(diagnostics,
                                                   output,
                                                   value,
                                                   ir_.value_template_parameters_.type[index],
                                                   ctx)};
                            error.value) {
                            return error;
                        }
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
auto CppRenderer::append_parameters(Diagnostics& diagnostics,
                                    std::string& output,
                                    std::span<FunctionParameterId const> parameters,
                                    RenderContext const& ctx,
                                    bool defaults) -> DiagnosticId {
    output += '(';
    auto const count{parameters.size()};
    for (std::size_t p{}; p < count; ++p) {
        if (p != 0) {
            output += ", ";
        }
        auto const parameter{parameters[p]};
        auto const view{ir_.get_view(parameter)};
        if (auto error{append_type(diagnostics, output, view.type, ctx)}; error.value) {
            return error;
        }

        auto const name{view.name};
        if (name.value != 0) {
            output += ' ';
            output += ir_.strings.view(name);
            state_.environments.declare(state_.current, name, CppDeclarationId{parameter});
        }
        if (auto const value{view.default_value}; value && defaults) {
            output += " = ";
            if (auto error{append_initializer(diagnostics, output, value, view.type, ctx)};
                error.value) {
                return error;
            }
        }
    }
    output += ')';
    return {};
}
auto CppRenderer::signature(Diagnostics& diagnostics,
                            std::uint32_t index,
                            RenderContext const& ctx,
                            EnvironmentId& environment) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    auto const& nodes{ir_.function_nodes_};
    auto const function{ir_.get_view(nodes.function[index])};
    auto const declaration{nodes.declaration[index] != 0};
    auto const header{nodes.is_header[index] != 0};
    auto const owner{nodes.owner[index]};
    auto const format{function.formatting};
    auto const implementation{function.implementation};
    if (auto failure{ir_.validate_function_node(diagnostics, index)}; failure.value) {
        auto expression_result{expression(diagnostics, function.name, ctx)};
        if (!expression_result) {
            return ioj::err<Result>(expression_result.error());
        }
        return ioj::err<Result>(
            diagnostics.add_context<
                DiagnosticKind::function_deleted_function_cannot_be_an_out_of_line_definition>(
                {}, FailureId::make(failure), (*std::move(expression_result))));
    }
    auto const return_syntax{nodes.return_syntax[index].value_or(function.return_syntax)};
    auto const receiver{function.receiver};
    std::string output;
    if (function.flags.is_nodiscard()) {
        output += "[[nodiscard]] ";
    }
    if (function.flags.is_noreturn()) {
        output += "[[noreturn]] ";
    }
    auto& state{state_};
    EnvironmentGuard const guard{state.current, state.current};
    auto const enclosing{state.current};
    auto template_environment_result{
        state.environments.append(diagnostics, enclosing, EnvironmentKind::template_)};
    if (!template_environment_result) {
        return ioj::err<Result>(template_environment_result.error());
    }
    auto const template_environment{(*template_environment_result)};
    state.current = template_environment;
    std::string template_text;
    if (auto const declaration{function.template_declaration}) {
        if (auto error{append_template(diagnostics, template_text, declaration, ctx)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }
    }
    if (function.flags.is_inline() && header && (owner || !in_record_scope(enclosing))) {
        output += "inline ";
    }
    if (receiver == FunctionReceiver::static_ && !owner) {
        output += "static ";
    }
    if (function.flags.is_constexpr()) {
        output += "constexpr ";
    }
    auto const export_specifier{(declaration || header) ? function.export_specifier : StringId{}};
    if (export_specifier.value != 0) {
        output += ir_.strings.view(export_specifier);
        output += ' ';
    }
    if (function.kind == FunctionKind::ordinary) {
        if (return_syntax == ReturnSyntax::trailing) {
            output += "auto";
        } else {
            if (auto error{append_type(diagnostics, output, function.return_type, ctx)};
                error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }
        }
        output += ' ';
    } else if (function.kind == FunctionKind::explicit_constructor && !owner) {
        output += "explicit ";
    }
    if (owner) {
        if (auto error{append_type(diagnostics, output, *owner, ctx)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        output += "::";
    }
    if (auto error{append_expr(diagnostics, output, function.name, ctx)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    state.current = enclosing;
    if (owner) {
        auto record_environment_result{record_environment(diagnostics, ir_.types.spelling(*owner))};
        if (!record_environment_result) {
            return ioj::err<Result>(record_environment_result.error());
        }
        state.current = (*record_environment_result);
    }
    auto const owner_environment{state.current};
    auto function_environment_result{
        state.environments.append(diagnostics, state.current, EnvironmentKind::function)};
    if (!function_environment_result) {
        return ioj::err<Result>(function_environment_result.error());
    }
    auto const function_environment{(*function_environment_result)};
    state.environments.import_symbols(function_environment, template_environment);
    state.current = function_environment;
    environment = function_environment;
    if (auto error{append_parameters(
            diagnostics, output, function.parameters, ctx, declaration || header)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    switch (receiver) {
        case FunctionReceiver::unqualified:
        case FunctionReceiver::static_:
            break;
        case FunctionReceiver::const_:
            output += " const";
            break;
        case FunctionReceiver::lvalue:
            output += " &";
            break;
        case FunctionReceiver::const_lvalue:
            output += " const &";
            break;
        case FunctionReceiver::rvalue:
            output += " &&";
            break;
        case FunctionReceiver::const_rvalue:
            output += " const &&";
            break;
    }
    auto const exception{function.exception_specification};
    switch (exception.kind) {
        case FunctionExceptionKind::potentially_throwing:
            break;
        case FunctionExceptionKind::noexcept_:
            output += " noexcept";
            break;
        case FunctionExceptionKind::conditional:
            output += " noexcept(";
            if (auto error{append_expr(diagnostics, output, exception.condition, ctx)};
                error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }

            output += ')';
            break;
    }
    if (function.kind == FunctionKind::ordinary && return_syntax == ReturnSyntax::trailing) {
        output += format.trailing_return_placement == FunctionTrailingReturnPlacement::next_line
                    ? "\n    -> "
                    : " -> ";
        if (auto error{append_type(diagnostics, output, function.return_type, ctx)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }
    }
    if (auto const clause{function.requires_clause}) {
        auto value_result{expression(diagnostics, clause, ctx)};
        if (!value_result) {
            return ioj::err<Result>(value_result.error());
        }
        auto const value{(*std::move(value_result))};
        switch (format.requires_placement) {
            case FunctionRequiresPlacement::trailing_next_line:
                output += "\n    requires ";
                output += value;
                break;
            case FunctionRequiresPlacement::trailing_same_line:
                output += " requires ";
                output += value;
                break;
            case FunctionRequiresPlacement::before_signature:
                output.insert(0, std::format("    requires {}\n", value));
                break;
        }
    }
    if (!declaration && implementation.kind == FunctionImplementationKind::body) {
        auto const initializers{implementation.initializers};
        auto const count{initializers.size()};
        auto initializer_ctx{ctx};
        initializer_ctx.indent_level = 1;
        for (std::size_t m{}; m < count; ++m) {
            auto const row{initializers[m].value};
            output += m == 0 ? "\n    : " : "\n    , ";
            output += ir_.strings.view(ir_.initializers_.member[row]);
            auto const member{
                state.environments.lookup_local(owner_environment, ir_.initializers_.member[row])};
            TypeDestination type{};
            if (member.status == LookupStatus::found) {
                auto declaration_destination_result{
                    declaration_destination(diagnostics, member.symbol)};
                if (!declaration_destination_result) {
                    return ioj::err<Result>(declaration_destination_result.error());
                }
                type = (*declaration_destination_result);
            }
            if (auto error{append_wrapped_initializer(diagnostics,
                                                      output,
                                                      ir_.initializers_.value[row],
                                                      type,
                                                      initializer_ctx,
                                                      false)};
                error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }
        }
    }
    if (!template_text.empty()) {
        template_text +=
            format.template_placement == FunctionTemplatePlacement::same_line ? " " : "\n";
        output.insert(0, template_text);
    }
    if (ioj::is_any(implementation.kind,
                    {FunctionImplementationKind::defaulted, FunctionImplementationKind::deleted})) {
        output += format.disposition_placement == FunctionDispositionPlacement::next_line ? "\n= "
                                                                                          : " = ";
        output +=
            implementation.kind == FunctionImplementationKind::defaulted ? "default" : "delete";
    }
    return ioj::ok<Result>(std::move(output));
}
auto CppRenderer::append_node(Diagnostics& diagnostics,
                              std::string& output,
                              NodeId node,
                              RenderContext const& ctx) -> DiagnosticId {
    auto& state{state_};
    EnvironmentGuard const scope_guard{state.current, state.current};
    auto const enclosing{state.current};
    auto const i{node.index()};
    auto indent = [&] { append_indent(output, ctx); };
    auto write = [&](std::string_view text) { append_indented(output, text, ctx); };
    auto write_prefix = [&](std::string_view text) {
        indent();
        output += text;
    };
    auto close = [&](std::string_view text) {
        output += '\n';
        indent();
        output += text;
    };
    auto type = [&](CppTypeId id) -> DiagnosticId {
        if (auto error{append_type(diagnostics, output, id, ctx)}; error.value) {
            return error;
        }
        return {};
    };
    auto text = [&](StringId id) { output += ir_.strings.view(id); };
    auto expr = [&](Syntax id) -> DiagnosticId {
        if (auto error{append_expr(diagnostics, output, id, ctx)}; error.value) {
            return error;
        }
        return {};
    };
    auto scoped_nodes = [&](ir::Range children) -> DiagnosticId {
        auto block_environment_result{block_environment(diagnostics, ir_.nodes(children))};
        if (!block_environment_result) {
            return block_environment_result.error();
        }
        EnvironmentGuard const guard{state.current, (*block_environment_result)};
        if (auto error{append_nodes(diagnostics, output, ir_.nodes(children), ctx.indent(), 1)};
            error.value) {
            return error;
        }

        return {};
    };
    auto template_prefix = [&](TemplateId declaration) -> DiagnosticId {
        if (declaration) {
            auto append_result{
                state.environments.append(diagnostics, state.current, EnvironmentKind::template_)};
            if (!append_result) {
                return append_result.error();
            }
            state.current = (*append_result);
            indent();
            if (auto error{append_template(diagnostics, output, declaration, ctx)}; error.value) {
                return error;
            }

            output += '\n';
        }
        return {};
    };
    auto include = [&](std::string_view path, bool system) {
        write_prefix("#include ");
        output += system ? '<' : '"';
        output += path;
        output += system ? '>' : '"';
    };
    auto initialize = [&](Syntax value, CppTypeId destination) -> DiagnosticId {
        if (value.kind() == SyntaxKind::initializer_list) {
            if (auto error{append_initializer_list(diagnostics,
                                                   output,
                                                   ir_.initializer_exprs_.elements[value.index()],
                                                   {destination, state_.current},
                                                   ctx,
                                                   true)};
                error.value) {
                return error;
            }

            return {};
        }

        if (auto error{append_wrapped_initializer(
                diagnostics, output, value, {destination, state_.current}, ctx, true)};
            error.value) {
            return error;
        }

        return {};
    };
    auto member = [&](auto const& members, std::string_view prefix) {
        indent();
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
        case NodeKind::raw: {
            std::string rendered{ir_.strings.view(ir_.raw_nodes_.text[i])};
            auto part_context{ctx};
            part_context.indent_level = 0;
            for (auto const part : ir_.exprs(ir_.raw_nodes_.parts[i])) {
                if (auto error{append_expr(diagnostics, rendered, part, part_context)};
                    error.value) {
                    return error;
                }
            }
            write(rendered);
            break;
        }
        case NodeKind::raw_lines: {
            auto const range{ir_.raw_lines_nodes_.lines[i]};
            auto const end{range.begin + range.count};
            for (auto line{range.begin}; line < end; ++line) {
                if (line != range.begin) {
                    output += '\n';
                }
                write(ir_.strings.view(ir_.raw_lines_[line]));
            }
            break;
        }
        case NodeKind::line_comment:
            write("// " + std::string{ir_.strings.view(ir_.line_comment_nodes_.text[i])});
            break;
        case NodeKind::line_directive:
            std::format_to(
                std::back_inserter(output), "#line {} \"", ir_.line_directive_nodes_.line[i]);
            append_escaped_cpp_string(output, ir_.strings.view(ir_.line_directive_nodes_.path[i]));
            output += '"';
            break;
        case NodeKind::block_comment:
            write(std::format("/* {} */",
                              std::string{ir_.strings.view(ir_.block_comment_nodes_.text[i])}));
            break;
        case NodeKind::block:
            write("{");
            output += '\n';
            auto block_environment_result{
                block_environment(diagnostics, ir_.nodes(ir_.block_nodes_.children[i]))};
            if (!block_environment_result) {
                return block_environment_result.error();
            }
            state.current = (*block_environment_result);
            if (auto error{append_nodes(
                    diagnostics, output, ir_.nodes(ir_.block_nodes_.children[i]), ctx.indent(), 1)};
                error.value) {
                return error;
            }

            close("}");
            break;
        case NodeKind::if_stmt: {
            auto branch{i};
            indent();
            for (;;) {
                output += ir_.if_stmt_nodes_.is_constexpr[branch] ? "if constexpr (" : "if (";
                if (auto error{expr(ir_.if_stmt_nodes_.condition[branch])}; error.value) {
                    return error;
                }

                output += ") {\n";
                if (auto error{scoped_nodes(ir_.if_stmt_nodes_.then_children[branch])};
                    error.value) {
                    return error;
                }

                close("}");
                auto const otherwise{ir_.if_stmt_nodes_.else_children[branch]};
                if (!otherwise) {
                    break;
                }
                auto const children{ir_.nodes(*otherwise)};
                if (children.size() == 1 && children.front().kind() == NodeKind::if_stmt) {
                    output += " else ";
                    branch = children.front().index();
                    continue;
                }
                output += " else {\n";
                if (auto error{scoped_nodes(*otherwise)}; error.value) {
                    return error;
                }

                close("}");
                break;
            }
            break;
        }
        case NodeKind::for_stmt: {
            auto const initializer{ir_.for_stmt_nodes_.initializer[i]};
            auto block_environment_result2{
                block_environment(diagnostics, std::span{&initializer, 1})};
            if (!block_environment_result2) {
                return block_environment_result2.error();
            }
            state.current = (*block_environment_result2);
            write_prefix("for (");
            auto initializer_context{ctx};
            initializer_context.indent_level = 0;
            if (auto error{append_node(diagnostics, output, initializer, initializer_context)};
                error.value) {
                return error;
            }

            output += ' ';
            if (auto error{expr(ir_.for_stmt_nodes_.condition[i])}; error.value) {
                return error;
            }

            output += "; ";
            if (auto error{expr(ir_.for_stmt_nodes_.increment[i])}; error.value) {
                return error;
            }

            output += ") {\n";
            if (auto error{scoped_nodes(ir_.for_stmt_nodes_.children[i])}; error.value) {
                return error;
            }

            close("}");
            break;
        }
        case NodeKind::switch_stmt: {
            write_prefix("switch (");
            if (auto error{expr(ir_.switch_stmt_nodes_.condition[i])}; error.value) {
                return error;
            }

            output += ") {";
            auto const range{ir_.switch_stmt_nodes_.cases[i]};
            for (auto const case_id : ir::range_values(ir_.case_references_, range)) {
                output += '\n';
                indent();
                if (auto const label{ir_.cases_.label[case_id.value]}) {
                    output += "case ";
                    if (auto error{expr(*label)}; error.value) {
                        return error;
                    }

                } else {
                    output += "default";
                }
                auto const row{case_id.value};
                auto const braced{ir_.cases_.braced[row]};
                output += braced ? ": {\n" : ":\n";
                if (auto error{scoped_nodes(ir_.cases_.body[row])}; error.value) {
                    return error;
                }

                if (braced) {
                    close("}");
                }
            }
            close("}");
            break;
        }
        case NodeKind::break_stmt:
            write("break;");
            break;
        case NodeKind::expr_stmt:
            indent();
            if (auto error{expr(ir_.expr_stmt_nodes_.expr[i])}; error.value) {
                return error;
            }

            output += ';';
            break;
        case NodeKind::declaration_macro:
            indent();
            if (auto error{expr(ir_.declaration_macros_[i])}; error.value) {
                return error;
            }

            output += ';';
            break;
        case NodeKind::return_stmt:
            write_prefix("return");
            if (auto const value{ir_.return_stmt_nodes_.expr[i]}) {
                output += ' ';
                if (auto error{append_initializer(
                        diagnostics, output, *value, ctx.return_destination, ctx)};
                    error.value) {
                    return error;
                }
            }
            output += ';';
            break;
        case NodeKind::assignment_stmt:
            indent();
            if (auto error{expr(ir_.assignment_stmt_nodes_.target[i])}; error.value) {
                return error;
            }

            output += " = ";
            auto value_destination_result{
                value_destination(diagnostics, ir_.assignment_stmt_nodes_.target[i])};
            if (!value_destination_result) {
                return value_destination_result.error();
            }
            if (auto error{append_initializer(diagnostics,
                                              output,
                                              ir_.assignment_stmt_nodes_.value[i],
                                              (*value_destination_result),
                                              ctx)};
                error.value) {
                return error;
            }

            output += ';';
            break;
        case NodeKind::variable_declaration_stmt: {
            auto const& variables{ir_.variable_declaration_stmt_nodes_};
            if (auto error{template_prefix(variables.template_declaration[i])}; error.value) {
                return error;
            }

            indent();
            auto const flags{variables.flags[i]};
            if (flags.is_inline()) {
                output += "inline ";
            }
            if (flags.is_constexpr()) {
                output += "constexpr ";
            }
            if (auto error{type(variables.type[i])}; error.value) {
                return error;
            }

            output += ' ';
            if (auto error{expr(variables.name[i])}; error.value) {
                return error;
            }

            declare_name(enclosing, variables.name[i], CppDeclarationId{node});
            if (auto const initializer{variables.initializer[i]}) {
                if (auto error{initialize(*initializer, variables.type[i])}; error.value) {
                    return error;
                }

            } else {
                output += "{}";
            }
            output += ';';
            break;
        }
        case NodeKind::static_assert_:
            write_prefix("static_assert(");
            if (auto error{expr(ir_.static_assert_nodes_.condition[i])}; error.value) {
                return error;
            }

            if (auto const message{ir_.strings.view(ir_.static_assert_nodes_.message[i])};
                !message.empty()) {
                output += ", \"";
                output += escape_cpp_string(message);
                output += '"';
            }
            output += ");";
            break;
        case NodeKind::new_lines:
            output.append(static_cast<std::size_t>(ir_.new_lines_nodes_.count[i]), '\n');
            break;
        case NodeKind::access_specifier: {
            auto const begin{output.size()};
            indent();
            if (ir_.access_specifier_nodes_.indentation[i] == AccessIndentation::outdented &&
                output.size() - begin >= 2) {
                output.resize(output.size() - 2);
            }
            output += to_serialized_string(ir_.access_specifier_nodes_.access[i]);
            output += ':';
            break;
        }
        case NodeKind::include: {
            auto const path{ir_.strings.view(ir_.include_nodes_.path[i])};
            include(path, include_is_system(path, ir_.include_nodes_.style[i]));
            break;
        }
        case NodeKind::include_dependencies: {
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
        case NodeKind::forward_declaration:
            if (auto error{template_prefix(ir_.forward_declaration_nodes_.template_declaration[i])};
                error.value) {
                return error;
            }

            indent();
            output += to_serialized_string(ir_.forward_declaration_nodes_.kind[i]);
            output += ' ';
            if (auto const specifier{ir_.forward_declaration_nodes_.export_specifier[i]};
                specifier.value != 0) {
                text(specifier);
                output += ' ';
            }
            if (auto error{expr(ir_.forward_declaration_nodes_.name[i])}; error.value) {
                return error;
            }

            output += ';';
            break;
        case NodeKind::friend_declaration: {
            if (auto error{template_prefix(ir_.friend_declaration_nodes_.template_declaration[i])};
                error.value) {
                return error;
            }

            write_prefix("friend ");
            auto const& declarations{ir_.friend_declaration_nodes_};
            auto const range{declarations.names[i]};
            auto const end{range.begin + range.count};
            for (auto index{range.begin}; index < end; ++index) {
                if (index != range.begin) {
                    output += ", ";
                }
                auto const name{declarations.members[index]};
                if (!ir_.strings.view(name).contains("::")) {
                    output += to_serialized_string(declarations.kind[i]);
                    output += ' ';
                }
                text(name);
            }
            output += ';';
            break;
        }
        case NodeKind::using_declaration:
            if (ir_.using_declaration_nodes_.name[i].value == 0) {
                auto const imported{ir_.using_declaration_nodes_.type[i]};
                auto const shape{ir_.types.shapes_[imported.value - 1]};
                auto const components{std::span{ir_.types.name_components_}.subspan(
                    shape.parts.begin, shape.parts.count)};
                auto target_result{
                    resolve_name(diagnostics, components, shape.origin, state_.current)};
                if (!target_result) {
                    return target_result.error();
                }
                auto const target{(*target_result)};
                if (target.prefix_size == components.size() &&
                    target.symbol.declaring_scope == state_.current &&
                    !in_record_scope(state_.current)) {
                    break;
                }
                write_prefix("using ");
                if (auto error{append_name(diagnostics,
                                           output,
                                           components.first(components.size() - 1),
                                           shape.origin)};
                    error.value) {
                    return error;
                }

                output += "::";
                text(components.back());
                output += ';';
                break;
            }
            if (auto error{template_prefix(ir_.using_declaration_nodes_.template_declaration[i])};
                error.value) {
                return error;
            }

            write_prefix("using ");
            text(ir_.using_declaration_nodes_.name[i]);
            output += " = ";
            if (auto error{type(ir_.using_declaration_nodes_.type[i])}; error.value) {
                return error;
            }

            output += ';';
            break;
        case NodeKind::instance_member:
            member(ir_.instance_members_, "");
            break;
        case NodeKind::constexpr_member: {
            if (auto error{template_prefix(ir_.constexpr_members_.template_declaration[i])};
                error.value) {
                return error;
            }

            member(ir_.constexpr_members_, "static constexpr ");
            break;
        }
        case NodeKind::function: {
            auto const function{ir_.get_view(ir_.function_nodes_.function[i])};
            EnvironmentId function_environment;
            auto signature_result{signature(diagnostics, i, ctx, function_environment)};
            if (!signature_result) {
                return signature_result.error();
            }
            write((*std::move(signature_result)));
            auto const implementation{function.implementation};
            if (ir_.function_nodes_.declaration[i] ||
                implementation.kind != FunctionImplementationKind::body) {
                output += ';';
                break;
            }
            auto const body{implementation.body};
            state.current = function_environment;
            auto block_environment_result3{block_environment(diagnostics, body)};
            if (!block_environment_result3) {
                return block_environment_result3.error();
            }
            state.current = (*block_environment_result3);
            auto const format{function.formatting};
            auto body_context{ctx};
            auto destination_type_result{
                destination_type(diagnostics, function.return_type, function_environment)};
            if (!destination_type_result) {
                return destination_type_result.error();
            }
            body_context.return_destination = (*destination_type_result);
            if (format.body_layout == FunctionBodyLayout::compact) {
                body_context.indent_level = 0;
                output += " { ";
                if (auto error{append_nodes(diagnostics, output, body, body_context, 1)};
                    error.value) {
                    return error;
                }

                output += " }";
            } else {
                if (format.opening_brace_placement ==
                    FunctionOpeningBracePlacement::separate_line) {
                    close("{");
                } else {
                    output += " {";
                }
                output += '\n';
                if (auto error{append_nodes(diagnostics, output, body, body_context.indent(), 1)};
                    error.value) {
                    return error;
                }

                close("}");
            }
            break;
        }
        case NodeKind::enum_: {
            write_prefix("enum");
            if (ir_.enum_nodes_.scoped[i]) {
                output += " class";
            }
            if (auto const specifier{ir_.enum_nodes_.export_specifier[i]}; specifier.value != 0) {
                output += ' ';
                output += ir_.strings.view(specifier);
            }
            output += ' ';
            text(ir_.enum_nodes_.name[i]);
            if (auto const underlying{ir_.enum_nodes_.underlying_type[i]};
                underlying.value != 0 && !ir_.types.spelling(underlying).empty()) {
                output += " : ";
                if (auto error{type(underlying)}; error.value) {
                    return error;
                }
            }
            output += " {\n";
            auto const range{ir_.enum_nodes_.values[i]};
            auto const end{range.begin + range.count};
            for (auto e{range.begin}; e < end; ++e) {
                auto const row{ir_.enumerator_references_[e].value};
                append_indented(output, ir_.strings.view(ir_.enumerators_.name[row]), ctx.indent());
                if (auto const initializer{ir_.enumerators_.initializer[row]}) {
                    output += " = ";
                    if (auto error{append_initializer(diagnostics,
                                                      output,
                                                      *initializer,
                                                      ir_.enum_nodes_.underlying_type[i],
                                                      ctx)};
                        error.value) {
                        return error;
                    }
                }
                output += ',';
                if (e + 1 < end) {
                    output += '\n';
                }
            }
            close("};");
            break;
        }
        case NodeKind::struct_: {
            if (auto const parameters{ir_.struct_nodes_.template_declaration[i]}) {
                if (auto error{template_prefix(parameters)}; error.value) {
                    return error;
                }

                if (auto const clause{ir_.struct_nodes_.requires_clause[i]}) {
                    write_prefix("    requires ");
                    if (auto error{expr(clause)}; error.value) {
                        return error;
                    }

                    output += '\n';
                }
            }
            indent();
            output += to_serialized_string(ir_.struct_nodes_.record_kind[i]);
            if (auto const specifier{ir_.struct_nodes_.export_specifier[i]}; specifier.value != 0) {
                output += ' ';
                output += ir_.strings.view(specifier);
            }
            output += ' ';
            if (auto error{expr(ir_.struct_nodes_.name[i])}; error.value) {
                return error;
            }

            bool first{true};
            for (auto const base : ir_.type_list(ir_.struct_nodes_.bases[i])) {
                output += first ? " : " : ", ";
                if (auto error{type(base)}; error.value) {
                    return error;
                }

                first = false;
            }
            auto member_context{ctx.indent()};
            state.current = state.node_environments.at(RenderState::node_key(node, enclosing));
            output += " {\n";
            if (auto error{append_nodes(diagnostics,
                                        output,
                                        ir_.nodes(ir_.struct_nodes_.children[i]),
                                        member_context,
                                        2)};
                error.value) {
                return error;
            }

            close("};");
            break;
        }
        case NodeKind::namespace_: {
            std::string const name{ir_.strings.view(ir_.namespace_nodes_.name[i])};
            write_prefix("namespace ");
            output += name;
            output += name.empty() ? "{\n" : " {\n";
            state.current = state.node_environments.at(RenderState::node_key(node, enclosing));
            if (auto error{append_nodes(
                    diagnostics, output, ir_.nodes(ir_.namespace_nodes_.children[i]), ctx, 2)};
                error.value) {
                return error;
            }

            close("} // namespace");
            if (!name.empty()) {
                output += ' ';
                output += name;
            }
            break;
        }
        case NodeKind::invalid:
            std::unreachable();
    }
    return {};
}
auto CppRenderer::append_nodes(Diagnostics& diagnostics,
                               std::string& output,
                               std::span<NodeId const> values,
                               RenderContext const& ctx,
                               int newlines) -> DiagnosticId {
    auto const start{output.size()};
    for (auto const node : values) {
        if (node.kind() == NodeKind::new_lines) {
            while (output.size() > start && output.back() == '\n') {
                output.pop_back();
            }
            output.append(static_cast<std::size_t>(ir_.new_lines_nodes_.count[node.index()]), '\n');
            continue;
        }
        auto const before_separator{output.size()};
        if (output.size() != start && output.back() != '\n') {
            output.append(static_cast<std::size_t>(newlines), '\n');
        }
        auto const before_node{output.size()};
        if (auto error{append_node(diagnostics, output, node, ctx)}; error.value) {
            return error;
        }

        if (output.size() == before_node) {
            output.resize(before_separator);
        }
    }
    return {};
}

auto CppRenderer::render(Diagnostics& diagnostics, Syntax syntax, RenderContext const& ctx)
    -> ErrorOr<std::string> {

    state_.clear();
    return expression(diagnostics, syntax, ctx);
}
auto CppRenderer::expression(Diagnostics& diagnostics, Syntax syntax, RenderContext const& ctx)
    -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    std::string output;
    if (auto error{append_expr(diagnostics, output, syntax, ctx)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    return ioj::ok<Result>(std::move(output));
}
auto CppRenderer::expr_precedence(Syntax syntax) -> int {
    return syntax.kind() == SyntaxKind::expression ? expr_precedence(syntax.expression()) : 12;
}
auto CppRenderer::append_expr(Diagnostics& diagnostics,
                              std::string& output,
                              Syntax syntax,
                              RenderContext const& ctx,
                              int minimum,
                              bool equal) -> DiagnosticId {
    auto const index{syntax.index()};
    auto append_arguments = [&](ir::Range range) -> DiagnosticId {
        bool first{true};
        for (auto argument : ir_.exprs(range)) {
            if (!first) {
                output += ", ";
            }
            if (auto error{append_expr(diagnostics, output, argument, ctx, 1)}; error.value) {
                return error;
            }

            first = false;
        }
        return {};
    };
    switch (syntax.kind()) {
        case SyntaxKind::expression:
            if (auto error{
                    append_expr(diagnostics, output, syntax.expression(), ctx, minimum, equal)};
                error.value) {
                return error;
            }

            break;
        case SyntaxKind::name:
            output += ir_.strings.view(ir_.named_exprs_.spelling[index]);
            break;
        case SyntaxKind::type_reference:
            if (auto error{append_type(diagnostics, output, CppTypeId{index}, ctx)}; error.value) {
                return error;
            }

            break;
        case SyntaxKind::macro_invocation:
            if (auto error{append_expr(diagnostics, output, ir_.call_exprs_.callee[index], ctx)};
                error.value) {
                return error;
            }

            output += '(';
            if (auto error{append_arguments(ir_.call_exprs_.arguments[index])}; error.value) {
                return error;
            }

            output += ')';
            break;
        case SyntaxKind::pack_expansion:
            if (auto error{append_expr(diagnostics, output, ir_.pack_patterns_[index], ctx, 1)};
                error.value) {
                return error;
            }

            output += "...";
            break;
        case SyntaxKind::capture:
        case SyntaxKind::reference_capture:
            if (syntax.kind() == SyntaxKind::reference_capture) {
                output += '&';
            }
            output += ir_.strings.view(StringId{index});
            break;
        case SyntaxKind::template_id:
            if (auto error{append_expr(
                    diagnostics, output, ir_.template_id_exprs_.callee[index], ctx, 12)};
                error.value) {
                return error;
            }

            output += '<';
            if (auto error{append_arguments(ir_.template_id_exprs_.arguments[index])};
                error.value) {
                return error;
            }

            output += '>';
            break;
        case SyntaxKind::member_name:
            if (auto error{
                    append_expr(diagnostics, output, ir_.member_exprs_.object[index], ctx, 12)};
                error.value) {
                return error;
            }

            output += ir_.member_exprs_.through_pointer[index] ? "->" : ".";
            output += ir_.strings.view(ir_.member_exprs_.member[index]);
            break;
        case SyntaxKind::scope_name:
            if (auto error{append_type(diagnostics, output, ir_.scope_name_owners_[index], ctx)};
                error.value) {
                return error;
            }

            output += "::";
            output += ir_.strings.view(ir_.scope_name_members_[index]);
            break;
        case SyntaxKind::initializer_list:
            if (auto error{append_initializer_list(
                    diagnostics, output, ir_.initializer_exprs_.elements[index], {}, ctx)};
                error.value) {
                return error;
            }

            break;
        case SyntaxKind::designated_initializer:
            output += '.';
            output += ir_.strings.view(ir_.designated_initializers_.member[index]);
            output += " = ";
            if (auto error{append_expr(
                    diagnostics, output, ir_.designated_initializers_.value[index], ctx)};
                error.value) {
                return error;
            }

            break;
        case SyntaxKind::authored_fragment:
            output += ir_.strings.view(ir_.authored_fragments_[index]);
            break;
        case SyntaxKind::invalid:
            std::unreachable();
    }
    return {};
}

} // namespace lispb::cpp
