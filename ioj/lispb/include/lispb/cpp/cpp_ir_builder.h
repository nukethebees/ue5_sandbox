#pragma once

#include "binary_operator.h"
#include "unary_operator.h"

#include "lispb/cpp/cpp_ir.h"
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/enumerator_definition.h>
#include <lispb/cpp/switches.h>
#include <lispb/language_keyword.h>

#include <concepts>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace lispb::cpp {
class CppIRBuilder {
  protected:
    CppIRBuilder(CppIR& new_target)
        : ir_{new_target} {}

    CppTypeId intern_type(std::string_view spelling, std::span<StringId const> dependencies = {}) {
        return ir_.types.intern(spelling, dependencies);
    }

    CppTypeId intern_type(std::string_view spelling,
                          std::initializer_list<std::string_view> dependencies) {
        return ir_.types.intern(spelling, dependencies);
    }

    template <std::same_as<StringId> Id>
    CppTypeId intern_type(std::string_view spelling, std::initializer_list<Id> dependencies) {
        return ir_.types.intern(spelling, std::span<StringId const>{dependencies});
    }

    CppTypeId named_type(std::string_view spelling, std::span<StringId const> dependencies = {}) {
        return ir_.types.named(spelling, dependencies);
    }

    CppTypeId named_type(std::string_view spelling,
                         std::initializer_list<std::string_view> dependencies) {
        return ir_.types.named(spelling, dependencies);
    }

    template <std::same_as<StringId> Id>
    CppTypeId named_type(std::string_view spelling, std::initializer_list<Id> dependencies) {
        return ir_.types.named(spelling, std::span<StringId const>{dependencies});
    }

    CppTypeId named_type(std::string_view spelling,
                         NameOrigin origin,
                         std::span<StringId const> dependencies = {}) {
        return ir_.types.named(spelling, origin, dependencies);
    }

    CppTypeId named_type(std::string_view spelling,
                         NameOrigin origin,
                         std::initializer_list<std::string_view> dependencies) {
        return ir_.types.named(spelling, origin, dependencies);
    }

    template <std::same_as<StringId> Id>
    CppTypeId named_type(std::string_view spelling,
                         NameOrigin origin,
                         std::initializer_list<Id> dependencies) {
        return ir_.types.named(spelling, origin, std::span<StringId const>{dependencies});
    }

    CppTypeId compose_type(std::span<CppTypePart const> parts) { return ir_.types.compose(parts); }

    CppTypeId compose_type(std::initializer_list<CppTypePart> parts) {
        return ir_.types.compose(parts);
    }

    CppTypeId decorate_type(CppTypeId base, std::string_view prefix, std::string_view suffix) {
        return ir_.types.decorate(base, prefix, suffix);
    }

    CppTypeId nested_type(CppTypeId owner, std::string_view member) {
        return ir_.types.nested_type(owner, member);
    }

    CppTypeId nested_type(CppTypeId owner, StringId member) {
        return ir_.types.nested_type(owner, member);
    }

    Expr scope_member(CppTypeId owner, std::string_view member) {
        return ir_.scope_member(owner, member);
    }

    Expr scope_member(CppTypeId owner, StringId member) { return ir_.scope_member(owner, member); }

    CppTypeId template_type(CppTypeId primary, std::span<CppTypeId const> arguments) {
        return ir_.types.template_type(primary, arguments);
    }

    CppTypeId template_type(CppTypeId primary, std::initializer_list<CppTypeId> arguments) {
        return ir_.types.template_type(primary, arguments);
    }

    NodeId add_record(RecordDefinition const& definition) { return ir_.add_record(definition); }

    Expr call(CppTypeId callee, std::span<Syntax const> arguments = {}) {
        return ir_.call(callee, arguments);
    }

    Expr call(CppTypeId callee, std::initializer_list<Syntax> arguments) {
        return ir_.call(callee, arguments);
    }

    Expr template_call(Syntax callee,
                       std::span<Syntax const> template_arguments,
                       std::span<Syntax const> arguments = {}) {
        return ir_.template_call(callee, template_arguments, arguments);
    }

    Expr template_call(Syntax callee,
                       std::span<Syntax const> template_arguments,
                       std::initializer_list<Syntax> arguments) {
        return ir_.template_call(callee, template_arguments, arguments);
    }

    Expr template_call(Syntax callee,
                       std::initializer_list<Syntax> template_arguments,
                       std::span<Syntax const> arguments = {}) {
        return ir_.template_call(callee, template_arguments, arguments);
    }

    Expr template_call(Syntax callee,
                       std::initializer_list<Syntax> template_arguments,
                       std::initializer_list<Syntax> arguments) {
        return ir_.template_call(callee, template_arguments, arguments);
    }

    StringId store_text(std::string_view value) { return ir_.store_text(value); }

    auto blank_line() -> NodeId { return ir_.blank_line(); }

    NodeId line_comment(std::string_view text) { return ir_.line_comment(text); }

    ioj::IndexSpan save_nodes(std::span<NodeId const> children) { return ir_.save_nodes(children); }

    ioj::IndexSpan save_nodes(std::initializer_list<NodeId> children) {
        return ir_.save_nodes(children);
    }

    NodeId if_stmt(Expr condition,
                   ioj::IndexSpan then_block,
                   bool is_constexpr = false,
                   std::optional<ioj::IndexSpan> else_block = {}) {
        return ir_.if_stmt(condition, then_block, is_constexpr, else_block);
    }

    NodeId switch_stmt(Expr condition, std::span<SwitchCase const> cases) {
        return ir_.switch_stmt(condition, cases);
    }

    NodeId expr_stmt(Expr expr) { return ir_.expr_stmt(expr); }
    NodeId return_stmt(std::optional<Syntax> expr = {}) { return ir_.return_stmt(expr); }

    NodeId variable(CppTypeId type,
                    Syntax name,
                    std::optional<Syntax> initializer = {},
                    VariableOptions options = {}) {
        return ir_.variable(type, name, initializer, options);
    }

    NodeId variable(CppTypeId type, StringId name, std::optional<Syntax> initializer = {}) {
        return ir_.variable(type, name, initializer);
    }

    NodeId variable(CppTypeId type, std::string_view name, std::optional<Syntax> initializer = {}) {
        return ir_.variable(type, name, initializer);
    }

    NodeId variable(std::string_view type,
                    std::string_view name,
                    std::optional<Syntax> initializer = {}) {
        return ir_.variable(type, name, initializer);
    }

    NodeId static_assertion(Expr condition) { return ir_.static_assertion(condition); }

    NodeId assertion(Expr condition) { return ir_.assertion(condition); }

    NodeId access(LanguageKeyword value = lispb::LanguageKeyword::Public) {
        return ir_.access(value);
    }

    NodeId include(StringId path, IncludeStyle style = IncludeStyle::inferred) {
        return ir_.include(path, style);
    }

    NodeId include_dependencies() { return ir_.include_dependencies(); }

    NodeId forward_declaration(Syntax name, TemplateId declaration = {}) {
        return ir_.forward_declaration(name, declaration);
    }

    NodeId using_declaration(StringId name, CppTypeId type, TemplateId declaration = {}) {
        return ir_.using_declaration(name, type, declaration);
    }

    NodeId using_declaration(std::string_view name, CppTypeId type, TemplateId declaration = {}) {
        return ir_.using_declaration(name, type, declaration);
    }

    NodeId using_import(CppTypeId qualified_name) { return ir_.using_import(qualified_name); }

    NodeId instance_member(CppTypeId type, StringId name, std::optional<Syntax> initializer = {}) {
        return ir_.instance_member(type, name, initializer);
    }

    NodeId instance_member(CppTypeId type,
                           std::string_view name,
                           std::optional<Syntax> initializer = {}) {
        return ir_.instance_member(type, name, initializer);
    }

    NodeId constexpr_member(CppTypeId type, StringId name, Syntax initializer) {
        return ir_.constexpr_member(type, name, initializer);
    }

    NodeId constexpr_member(CppTypeId type, std::string_view name, Syntax initializer) {
        return ir_.constexpr_member(type, name, initializer);
    }

    NodeId enumeration(StringId name,
                       CppTypeId underlying_type,
                       std::span<EnumeratorDefinition const> values) {
        return ir_.enumeration(name, underlying_type, values);
    }

    NodeId enumeration(StringId name,
                       CppTypeId underlying_type,
                       std::initializer_list<EnumeratorDefinition> values) {
        return ir_.enumeration(name, underlying_type, values);
    }

    NodeId namespace_node(StringId name, std::span<NodeId const> children) {
        return ir_.namespace_node(name, children);
    }

    NodeId namespace_node(StringId name, std::initializer_list<NodeId> children) {
        return ir_.namespace_node(name, children);
    }

    NodeId namespace_node(std::string_view name, std::span<NodeId const> children) {
        return ir_.namespace_node(name, children);
    }

    NodeId namespace_node(std::string_view name, std::initializer_list<NodeId> children) {
        return ir_.namespace_node(name, children);
    }

    TemplateParameterId type_template_parameter(StringId name) {
        return ir_.type_template_parameter(name);
    }

    TemplateParameterId value_template_parameter(CppTypeId type, StringId name = {}) {
        return ir_.value_template_parameter(type, name);
    }

    TemplateId template_declaration(std::span<TemplateParameterId const> parameters) {
        return ir_.template_declaration(parameters);
    }

    TemplateId template_declaration(std::initializer_list<TemplateParameterId> parameters) {
        return ir_.template_declaration(parameters);
    }

    TemplateId template_specialization() { return ir_.template_specialization(); }

    FunctionParameterId parameter(CppTypeId type, StringId name = {}) {
        return ir_.parameter(type, name);
    }

    FunctionParameterId parameter(CppTypeId type, std::string_view name) {
        return ir_.parameter(type, name);
    }

    FunctionParameterId parameter(std::string_view type, std::string_view name = {}) {
        return ir_.parameter(type, name);
    }

    NodeId add_function(FunctionDefinition const& definition) {
        return ir_.add_function(definition);
    }

    NodeId raw_lines(std::span<StringId const> lines) { return ir_.raw_lines(lines); }

    Syntax name(std::string_view value, std::span<StringId const> dependencies = {}) {
        return ir_.name(value, dependencies);
    }

    Syntax name(StringId value, std::span<StringId const> dependencies = {}) {
        return ir_.name(value, dependencies);
    }

    Syntax name(std::string_view value, std::initializer_list<StringId> dependencies) {
        return ir_.name(value, dependencies);
    }

    Syntax member_name(Expr object, std::string_view member) {
        return ir_.member_name(object, member);
    }

    Syntax scope_name(CppTypeId owner, std::string_view member) {
        return ir_.scope_name(owner, member);
    }

    Syntax scope_name(CppTypeId owner, StringId member) { return ir_.scope_name(owner, member); }

    Expr literal(CppTypeId type, std::string_view spelling) { return ir_.literal(type, spelling); }

    Expr named(std::string_view value, std::span<StringId const> dependencies = {}) {
        return ir_.named(value, dependencies);
    }

    Expr named(StringId value, std::span<StringId const> dependencies = {}) {
        return ir_.named(value, dependencies);
    }

    Expr named(std::string_view value, std::initializer_list<StringId> dependencies) {
        return ir_.named(value, dependencies);
    }

    Expr literal(auto&& value) { return ir_.literal(std::forward<decltype(value)>(value)); }

    Expr string_literal(std::string_view value) { return ir_.string_literal(value); }

    Expr string_literal(StringId value) { return ir_.string_literal(value); }

    Expr call(Syntax callee, std::span<Syntax const> arguments = {}) {
        return ir_.call(callee, arguments);
    }

    Expr call(Syntax callee, std::initializer_list<Syntax> arguments) {
        return ir_.call(callee, arguments);
    }

    Expr member_access(Expr object, std::string_view member) {
        return ir_.member_access(object, member);
    }

    Expr member_access(Expr object, StringId member) { return ir_.member_access(object, member); }

    Expr member_call(Expr object, std::string_view member, std::span<Syntax const> arguments = {}) {
        return ir_.member_call(object, member, arguments);
    }

    Expr
        member_call(Expr object, std::string_view member, std::initializer_list<Syntax> arguments) {
        return ir_.member_call(object, member, arguments);
    }

    Expr member_call(Expr object, StringId member, std::span<Syntax const> arguments = {}) {
        return ir_.member_call(object, member, arguments);
    }

    Expr member_call(Expr object, StringId member, std::initializer_list<Syntax> arguments) {
        return ir_.member_call(object, member, arguments);
    }

    Expr unary(UnaryOperator operation, Expr operand) { return ir_.unary(operation, operand); }

    Expr subscript(Expr object, Expr index) { return ir_.subscript(object, index); }

    Expr binary(BinaryOperator operation, Expr left, Expr right) {
        return ir_.binary(operation, left, right);
    }

    Expr size_of(CppTypeId type) { return ir_.size_of(type); }

    Expr size_of(Expr operand) { return ir_.size_of(operand); }

    Expr align_of(CppTypeId type) { return ir_.align_of(type); }

    Syntax type_reference(CppTypeId type) { return ir_.type_reference(type); }

    CppTypeId decltype_type(Expr operand) { return ir_.decltype_type(operand); }

    CppTypeId template_type(CppTypeId primary, std::span<Syntax const> arguments) {
        return ir_.template_type(primary, arguments);
    }

    CppTypeId template_type(CppTypeId primary, std::initializer_list<Syntax> arguments) {
        return ir_.template_type(primary, arguments);
    }

    Syntax template_id(Syntax callee, std::span<Syntax const> arguments) {
        return ir_.template_id(callee, arguments);
    }

    Syntax template_id(Syntax callee, std::initializer_list<Syntax> arguments) {
        return ir_.template_id(callee, arguments);
    }

    Expr static_cast_expr(CppTypeId type, Expr operand) {
        return ir_.static_cast_expr(type, operand);
    }

    Syntax init_list(std::span<Syntax const> elements) { return ir_.init_list(elements); }

    Expr init_list(std::span<Syntax const> elements, CppTypeId type) {
        return ir_.init_list(elements, type);
    }

    Syntax init_list(std::initializer_list<Syntax> elements) { return ir_.init_list(elements); }

    Expr init_list(std::initializer_list<Syntax> elements, CppTypeId type) {
        return ir_.init_list(elements, type);
    }

  private:
    CppIR& ir_;
};
} // namespace lispb::cpp
