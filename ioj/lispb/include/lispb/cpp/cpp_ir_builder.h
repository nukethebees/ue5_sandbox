#pragma once

#include "binary_operator.h"
#include "unary_operator.h"

#include "lispb/cpp/cpp_ir.h"
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/enumerator_definition.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>

#include <utility>

namespace lispb::cpp {
class CppIRBuilder {
  protected:
    CppIRBuilder(CppIR& new_target)
        : ir_{new_target} {}

    Strings& type_strings() const { return ir_.types.strings(); }

    StandardTypes const& std_types() const { return ir_.types.standard_types(); }

    CppTypeId intern_type(std::string_view spelling,
                          std::span<TypeDependencyId const> dependencies = {}) {
        return ir_.types.intern(spelling, dependencies);
    }

    CppTypeId intern_type(std::string_view spelling,
                          std::initializer_list<TypeDependencyId> dependencies) {
        return ir_.types.intern(spelling, dependencies);
    }

    CppTypeId named_type(std::string_view spelling,
                         std::span<TypeDependencyId const> dependencies = {}) {
        return ir_.types.named(spelling, dependencies);
    }

    CppTypeId named_type(std::string_view spelling,
                         std::initializer_list<TypeDependencyId> dependencies) {
        return ir_.types.named(spelling, dependencies);
    }

    CppTypeId named_type(std::string_view spelling,
                         NameOrigin origin,
                         std::span<TypeDependencyId const> dependencies = {}) {
        return ir_.types.named(spelling, origin, dependencies);
    }

    CppTypeId named_type(std::string_view spelling,
                         NameOrigin origin,
                         std::initializer_list<TypeDependencyId> dependencies) {
        return ir_.types.named(spelling, origin, dependencies);
    }

    CppTypeId reference_type(CppTypeId type) { return ir_.types.reference(type); }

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

    std::string_view type_spelling(CppTypeId type) const { return ir_.types.spelling(type); }

    StringId type_spelling_id(CppTypeId type) const { return ir_.types.spelling_id(type); }

    std::span<TypeDependencyId const> type_dependencies(CppTypeId type) const {
        return ir_.types.dependencies(type);
    }

    TypeDependencyId dependency(std::string_view spelling,
                                std::optional<std::string_view> header = std::nullopt) {
        return ir_.types.dependency(spelling, header);
    }

    NodeId add_record(RecordDefinition const& definition) { return ir_.add_record(definition); }

    CppFileId add_file(CppFileDefinition const& definition) { return ir_.files.add(definition); }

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

    NodeId line_comment(std::string_view text) { return ir_.line_comment(text); }

    ioj::IndexSpan save_nodes(std::span<NodeId const> children) { return ir_.save_nodes(children); }

    ioj::IndexSpan save_nodes(std::initializer_list<NodeId> children) {
        return ir_.save_nodes(children);
    }

    NodeId if_stmt(Expr condition,
                   ioj::IndexSpan then_block,
                   std::optional<ioj::IndexSpan> else_block = {},
                   bool is_constexpr = false) {
        return ir_.if_stmt(condition, then_block, else_block, is_constexpr);
    }

    SwitchCaseId switch_case(std::optional<Expr> label, ioj::IndexSpan body, bool braced = true) {
        return ir_.switch_case(label, body, braced);
    }

    NodeId switch_stmt(Expr condition, std::span<SwitchCaseId const> cases) {
        return ir_.switch_stmt(condition, cases);
    }

    NodeId switch_stmt(Expr condition, std::initializer_list<SwitchCaseId> cases) {
        return ir_.switch_stmt(condition, cases);
    }

    NodeId expr_stmt(Expr expr) { return ir_.expr_stmt(expr); }
    NodeId return_stmt(std::optional<Syntax> expr = {}) { return ir_.return_stmt(expr); }
    NodeId assignment(Expr target, Syntax value) { return ir_.assignment(target, value); }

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

    NodeId static_assertion(Expr condition, StringId message = {}) {
        return ir_.static_assertion(condition, message);
    }

    NodeId assertion(Expr condition) { return ir_.assertion(condition); }

    NodeId access(LanguageKeyword value = lispb::LanguageKeyword::public_) {
        return ir_.access(value);
    }

    NodeId include(StringId path, IncludeStyle style = IncludeStyle::inferred) {
        return ir_.include(path, style);
    }

    NodeId include_dependencies() { return ir_.include_dependencies(); }

    NodeId forward_declaration(Syntax name,
                               TemplateId declaration = {},
                               StringId export_specifier = {}) {
        return ir_.forward_declaration(name, declaration, export_specifier);
    }

    NodeId using_declaration(StringId name, CppTypeId type) {
        return ir_.using_declaration(name, type);
    }

    NodeId using_import(CppTypeId qualified_name) { return ir_.using_import(qualified_name); }

    NodeId instance_member(CppTypeId type, StringId name, std::optional<Syntax> initializer = {}) {
        return ir_.instance_member(type, name, initializer);
    }

    NodeId constexpr_member(CppTypeId type, StringId name, Syntax initializer) {
        return ir_.constexpr_member(type, name, initializer);
    }

    NodeId enumeration(StringId name,
                       CppTypeId underlying_type,
                       std::span<EnumeratorDefinition const> values,
                       StringId export_specifier = {}) {
        return ir_.enumeration(name, underlying_type, values, export_specifier);
    }

    NodeId enumeration(StringId name,
                       CppTypeId underlying_type,
                       std::initializer_list<EnumeratorDefinition> values,
                       StringId export_specifier = {}) {
        return ir_.enumeration(name, underlying_type, values, export_specifier);
    }

    NodeId namespace_node(StringId name, std::span<NodeId const> children) {
        return ir_.namespace_node(name, children);
    }

    NodeId namespace_node(StringId name, std::initializer_list<NodeId> children) {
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

    MemberInitializerId member_initializer(StringId member, Syntax value) {
        return ir_.member_initializer(member, value);
    }

    NodeId add_function(FunctionDefinition const& definition) {
        return ir_.add_function(definition);
    }

    NodeId raw_lines(std::span<StringId const> lines) { return ir_.raw_lines(lines); }

    Syntax name(std::string_view value, std::span<TypeDependencyId const> dependencies = {}) {
        return ir_.name(value, dependencies);
    }

    Syntax name(StringId value, std::span<TypeDependencyId const> dependencies = {}) {
        return ir_.name(value, dependencies);
    }

    Syntax name(std::string_view value, std::initializer_list<TypeDependencyId> dependencies) {
        return ir_.name(value, dependencies);
    }

    Expr reference(Syntax symbol, CppTypeId type) { return ir_.reference(symbol, type); }

    Syntax authored_fragment(std::string_view value) { return ir_.authored_fragment(value); }

    Syntax authored_fragment(StringId value) { return ir_.authored_fragment(value); }

    Syntax member_name(Expr object, std::string_view member) {
        return ir_.member_name(object, member);
    }

    Syntax member_name(Expr object, StringId member) { return ir_.member_name(object, member); }

    Syntax scope_name(CppTypeId owner, std::string_view member) {
        return ir_.scope_name(owner, member);
    }

    Syntax scope_name(CppTypeId owner, StringId member) { return ir_.scope_name(owner, member); }

    Expr literal(CppTypeId type, std::string_view spelling) { return ir_.literal(type, spelling); }

    Expr named(std::string_view value, std::span<TypeDependencyId const> dependencies = {}) {
        return ir_.named(value, dependencies);
    }

    Expr named(StringId value, std::span<TypeDependencyId const> dependencies = {}) {
        return ir_.named(value, dependencies);
    }

    Expr named(std::string_view value, std::initializer_list<TypeDependencyId> dependencies) {
        return ir_.named(value, dependencies);
    }

    Expr literal(auto&& value) { return ir_.literal(std::forward<decltype(value)>(value)); }

    Expr string_literal(std::string_view value) { return ir_.string_literal(value); }

    Expr string_literal(StringId value) { return ir_.string_literal(value); }

    Expr raw_expr(CppTypeId type, StringId value) { return ir_.raw_expr(type, value); }

    Expr call(Syntax callee, std::span<Syntax const> arguments = {}) {
        return ir_.call(callee, arguments);
    }

    Expr lambda(std::initializer_list<FunctionParameterId> parameters, ioj::IndexSpan body) {
        return ir_.lambda(parameters, body);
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

    Expr this_member_call(std::string_view member, std::span<Syntax const> arguments = {}) {
        return ir_.this_member_call(member, arguments);
    }

    Expr this_member_call(std::string_view member, std::initializer_list<Syntax> arguments) {
        return ir_.this_member_call(member, arguments);
    }

    Expr this_member_call(StringId member, std::span<Syntax const> arguments = {}) {
        return ir_.this_member_call(member, arguments);
    }

    Expr this_member_call(StringId member, std::initializer_list<Syntax> arguments) {
        return ir_.this_member_call(member, arguments);
    }

    Expr unary(UnaryOperator operation, Expr operand) { return ir_.unary(operation, operand); }

    Expr address_of(Syntax symbol) { return ir_.address_of(symbol); }

    Expr subscript(Expr object, Expr index) { return ir_.subscript(object, index); }

    Expr binary(BinaryOperator operation, Expr left, Expr right) {
        return ir_.binary(operation, left, right);
    }

    Syntax type_reference(CppTypeId type) { return ir_.type_reference(type); }

    CppTypeId decltype_type(Expr operand) { return ir_.decltype_type(operand); }

    CppTypeId template_type(CppTypeId primary, std::span<Syntax const> arguments) {
        return ir_.template_type(primary, arguments);
    }

    CppTypeId template_type(CppTypeId primary, std::initializer_list<Syntax> arguments) {
        return ir_.template_type(primary, arguments);
    }

    Expr parenthesized(Expr expr) { return ir_.parenthesized(expr); }

    Syntax template_id(Syntax callee, std::span<Syntax const> arguments) {
        return ir_.template_id(callee, arguments);
    }

    Syntax template_id(Syntax callee, std::initializer_list<Syntax> arguments) {
        return ir_.template_id(callee, arguments);
    }

    Expr static_cast_expr(CppTypeId type, Expr operand) {
        return ir_.static_cast_expr(type, operand);
    }

    Expr sizeof_type(CppTypeId type) { return ir_.sizeof_type(type); }

    Syntax init_list(std::span<Syntax const> elements) { return ir_.init_list(elements); }

    Expr init_list(std::span<Syntax const> elements, CppTypeId type) {
        return ir_.init_list(elements, type);
    }

    Syntax designated_initializer(StringId member, Syntax value) {
        return ir_.designated_initializer(member, value);
    }

    Syntax init_list(std::initializer_list<Syntax> elements) { return ir_.init_list(elements); }

    Expr init_list(std::initializer_list<Syntax> elements, CppTypeId type) {
        return ir_.init_list(elements, type);
    }

  private:
    CppIR& ir_;
};
} // namespace lispb::cpp
