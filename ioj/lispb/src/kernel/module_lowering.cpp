#include "lowering.h"

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_files.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_flags.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/modules.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/nodes.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/indices.h>
#include <lispb/kernel/expression_id.h>
#include <lispb/kernel/expression_kind.h>
#include <lispb/kernel/indices.h>
#include <lispb/kernel/operation_kind.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::kernel {
namespace {

auto parameter_type(lispb::cpp::CppIR& cpp,
                    Document const& document,
                    ExpandedVariantId const id,
                    std::size_t const index,
                    bool const raw) -> lispb::cpp::CppTypeId {
    auto const& expanded{document.expanded_variants};
    auto const type{standard_type(cpp.types, expanded.type(id))};
    if (expanded.storage(id)[index] == lispb::LanguageKeyword::scalar) {
        return type;
    }
    auto const target{is_target(document, id, index)};
    if (raw) {
        return cpp.types.decorate(type, "", target ? "*" : " const*");
    }
    return cpp.types.template_type(cpp.types.std.span,
                                   {target ? type : cpp.types.decorate(type, "", " const")});
}

auto parameters(lispb::cpp::CppIR& cpp,
                Document const& document,
                ExpandedVariantId const id,
                bool const raw) -> std::vector<lispb::cpp::FunctionParameterId> {
    auto const& expanded{document.expanded_variants};
    std::vector<lispb::cpp::FunctionParameterId> result;
    auto const operation{expanded.operation(id)};
    auto const count{document.operations.operands(operation).size()};
    for (std::size_t index{}; index < count; ++index) {
        auto const type{parameter_type(cpp, document, id, index, raw)};
        for (auto const& name : operand_names(document, id, index)) {
            result.push_back(cpp.parameter(type, name));
        }
    }
    if (document.variants.kind(expanded.variant(id)) == lispb::LanguageKeyword::out_of_place) {
        auto const scalar{standard_type(cpp.types, expanded.type(id))};
        auto const type{raw ? cpp.types.decorate(scalar, "", "*")
                            : cpp.types.template_type(cpp.types.std.span, {scalar})};
        for (auto const& name : output_names(document, id)) {
            result.push_back(cpp.parameter(type, name));
        }
    }
    if (raw) {
        result.push_back(
            cpp.parameter(cpp.types.decorate(cpp.types.std.size_t, "", " const"), "count"));
    }
    return result;
}

auto lower_expression(lispb::cpp::CppIR& cpp,
                      ExpressionId const expression,
                      Document const& document,
                      ExpandedVariantId const id,
                      lispb::cpp::CppTypeId const concrete_type,
                      std::string_view const component) -> lispb::cpp::Expr {
    auto const& expanded{document.expanded_variants};
    switch (expression.kind()) {
        case ExpressionKind::reference: {
            auto const index{document.operand_index(expanded.operation(id),
                                                    document.expressions.operand(expression))};
            auto const operand{document.expressions.operand(expression)};
            auto name{document.text(document.operands.name(operand))};
            if (document.operands.is_component(operand)) {
                name += '_';
                name += component;
            }
            auto const reference{document.operands.is_component(operand)
                                     ? cpp.named(name)
                                     : cpp.named(document.operands.name(operand))};
            return expanded.storage(id)[index] == lispb::LanguageKeyword::array
                     ? cpp.subscript(reference, cpp.named("i"))
                     : reference;
        }
        case ExpressionKind::integer: {
            auto const value{document.expressions.integer(expression)};
            auto const magnitude{cpp.literal(value.magnitude)};
            if (value.negative) {
                if (expanded.type(id) == lispb::LanguageKeyword::int32) {
                    return cpp.static_cast_expr(
                        concrete_type, cpp.literal(-static_cast<std::int64_t>(value.magnitude)));
                }
                return cpp.unary(lispb::cpp::UnaryOperator::negate,
                                 cpp.static_cast_expr(concrete_type, magnitude));
            }
            return cpp.static_cast_expr(concrete_type, magnitude);
        }
        case ExpressionKind::float32:
            return cpp.static_cast_expr(concrete_type,
                                        cpp.literal(document.expressions.float32(expression)));
        case ExpressionKind::float64:
            return cpp.static_cast_expr(concrete_type,
                                        cpp.literal(document.expressions.float64(expression)));
        case ExpressionKind::constant: {
            auto const limits{
                cpp.types.template_type(cpp.types.std.numeric_limits, {concrete_type})};
            auto const constant = [&](std::string_view name) {
                return cpp.call(cpp.scope_name(limits, name));
            };
            if (document.expressions.constant(expression) == lispb::LanguageKeyword::nan) {
                return constant("quiet_NaN");
            }
            auto const infinity{constant("infinity")};
            if (document.expressions.constant(expression) == lispb::LanguageKeyword::infinity) {
                return infinity;
            }
            return cpp.unary(lispb::cpp::UnaryOperator::negate, infinity);
        }
        case ExpressionKind::binary: {
            using BinOp = lispb::cpp::BinaryOperator;
            BinOp operation{};
            switch (document.expressions.operation(expression)) {
                case lispb::LanguageKeyword::add:
                    operation = BinOp::add;
                    break;
                case lispb::LanguageKeyword::subtract:
                    operation = BinOp::subtract;
                    break;
                case lispb::LanguageKeyword::multiply:
                    operation = BinOp::multiply;
                    break;
                case lispb::LanguageKeyword::divide:
                    operation = BinOp::divide;
                    break;
                default:
                    std::unreachable();
            }
            auto const left{lower_expression(cpp,
                                             document.expressions.left(expression),
                                             document,
                                             id,
                                             concrete_type,
                                             component)};
            auto const right {lower_expression(cpp,
                                              document.expressions.right(expression),
                                              document,
                                              id,
                                              concrete_type,
                                              compo        default:
            std::unreachable();
            }
            n cpp.binary(operation, left, right);
        }
    }
    std::unreachable();
}

auto raw_body(lispb::cpp::CppIR& cpp, Document const& document, ExpandedVariantId const id)
    -> lispb::cpp::Nodes {
    auto const& expanded{document.expanded_variants};
    auto const operation{expanded.operation(id)};
    auto const concrete_type{standard_type(cpp.types, expanded.type(id))};
    auto const destinations{
        document.variants.kind(expanded.variant(id)) == lispb::LanguageKeyword::in_place
            ? operand_names(document,
                            id,
                            document.operand_index(expanded.operation(id),
                                                   *document.variants.target(expanded.variant(id))))
            : output_names(document, id)};
    lispb::cpp::Nodes assignments;
    auto const count{destinations.size()};
    for (std::size_t index{}; index < count; ++index) {
        auto const component{operation.kind() == OperationKind::component_map
                                 ? document.text(document.operations.components(operation)[index])
                                 : std::string{}};
        auto const value{lower_expression(cpp,
                                          document.operations.expression(operation),
                                          document,
                                          id,
                                          concrete_type,
                                          component)};
        assignments.push_back(
            cpp.assignment(cpp.subscript(cpp.named(destinations[index]), cpp.named("i")), value));
    }
    auto const index{cpp.named("i")};
    auto const initializer{cpp.variable(cpp.types.std.size_t, "i")};
    auto const condition{cpp.binary(lispb::cpp::BinaryOperator::less, index, cpp.named("count"))};
    auto const increment{cpp.unary(lispb::cpp::UnaryOperator::preincrement, index)};
    return {cpp.for_stmt(initializer, condition, increment, cpp.block(std::move(assignments)))};
}

auto member_call(lispb::cpp::CppIR& cpp,
                 std::string_view const object,
                 std::string_view const member) -> lispb::cpp::Expr {
    return cpp.member_call(cpp.named(object), member);
}

auto raw_arguments(lispb::cpp::CppIR& cpp, Document const& document, ExpandedVariantId const id)
    -> std::vector<lispb::cpp::Syntax> {
    auto const& expanded{document.expanded_variants};
    std::vector<lispb::cpp::Syntax> result;
    auto const count{document.operations.operands(expanded.operation(id)).size()};
    for (std::size_t index{}; index < count; ++index) {
        for (auto const& name : operand_names(document, id, index)) {
            result.push_back(expanded.storage(id)[index] == lispb::LanguageKeyword::array
                                 ? member_call(cpp, name, "data")
                                 : cpp.named(name));
        }
    }
    if (document.variants.kind(expanded.variant(id)) == lispb::LanguageKeyword::out_of_place) {
        for (auto const& name : output_names(document, id)) {
            result.push_back(member_call(cpp, name, "data"));
        }
    }
    result.push_back(cpp.named("count"));
    return result;
}

auto checked_condition(lispb::cpp::CppIR& cpp,
                       lispb::cpp::Expr const condition,
                       std::string const& detail_namespace) -> lispb::cpp::NodeId {
    return cpp.expr_stmt(cpp.call(cpp.types.named(detail_namespace + "::require"), {condition}));
}

auto overlap_check(lispb::cpp::CppIR& cpp,
                   std::string const& detail_namespace,
                   std::string const& lhs,
                   std::string const& rhs) -> lispb::cpp::NodeId {
    auto const overlaps{cpp.call(cpp.types.named(detail_namespace + "::ranges_overlap"),
                                 {member_call(cpp, lhs, "data"),
                                  member_call(cpp, lhs, "size_bytes"),
                                  member_call(cpp, rhs, "data"),
                                  member_call(cpp, rhs, "size_bytes")})};
    auto const condition{cpp.unary(lispb::cpp::UnaryOperator::logical_not, overlaps)};
    return checked_condition(cpp, condition, detail_namespace);
}

auto public_body(lispb::cpp::CppIR& cpp,
                 Document const& document,
                 ExpandedVariantId const id,
                 std::string const& detail_namespace) -> lispb::cpp::Nodes {
    auto const& expanded{document.expanded_variants};
    lispb::cpp::Nodes output;
    auto const source{count_source(document, id)};
    output.push_back(cpp.variable("auto const", "count", member_call(cpp, source, "size")));
    auto const arrays{array_names(document, id)};
    for (auto const& array : arrays) {
        if (array == source) {
            continue;
        }
        auto const condition{cpp.binary(lispb::cpp::BinaryOperator::equal,
                                        member_call(cpp, array, "size"),
                                        cpp.named("count"))};
        output.push_back(checked_condition(cpp, condition, detail_namespace));
    }
    auto const operation{expanded.operation(id)};
    auto const targets{
        document.variants.kind(expanded.variant(id)) == lispb::LanguageKeyword::out_of_place
            ? output_names(document, id)
            : operand_names(
                  document,
                  id,
                  document.operand_index(expanded.operation(id),
                                         *document.variants.target(expanded.variant(id))))};
    auto const pairwise{document.operations.aliasing(operation) ==
                        lispb::LanguageKeyword::pairwise_disjoint};
    auto const count{arrays.size()};
    for (std::size_t lhs{}; lhs < count; ++lhs) {
        for (auto rhs{lhs + 1}; rhs < count; ++rhs) {
            if (pairwise || std::ranges::contains(targets, arrays[lhs])) {
                output.push_back(overlap_check(cpp, detail_namespace, arrays[lhs], arrays[rhs]));
            } else if (std::ranges::contains(targets, arrays[rhs])) {
                output.push_back(overlap_check(cpp, detail_namespace, arrays[rhs], arrays[lhs]));
            }
        }
    }
    auto const name{std::format("{}::{}", detail_namespace, raw_name(document, id))};
    output.push_back(
        cpp.expr_stmt(cpp.call(cpp.types.named(name), raw_arguments(cpp, document, id))));
    return output;
}

auto overlap_helper(lispb::cpp::CppIR& cpp) -> lispb::cpp::NodeId {
    using CppBinaryOperator = lispb::cpp::BinaryOperator;
    auto const pointer_type{cpp.types.decorate(cpp.types.std.void_, "", " const* const")};
    auto const size_type{cpp.types.decorate(cpp.types.std.size_t, "", " const")};
    auto const address_type{cpp.types.std.uintptr_t};
    auto const lhs_size{cpp.named("lhs_size")};
    auto const rhs_size{cpp.named("rhs_size")};
    auto const lhs_address{cpp.named("lhs_address")};
    auto const rhs_address{cpp.named("rhs_address")};
    lispb::cpp::FunctionDefinition const function{
        .name = cpp.name("ranges_overlap"),
        .return_type = cpp.types.std.bool_,
        .parameters = {cpp.parameter(pointer_type, "lhs"),
                       cpp.parameter(size_type, "lhs_size"),
                       cpp.parameter(pointer_type, "rhs"),
                       cpp.parameter(size_type, "rhs_size")},
        .implementation =
            {.kind = lispb::cpp::FunctionImplementationKind::body,
             .body =
                 {cpp.if_stmt(
                      cpp.binary(CppBinaryOperator::logical_or,
                                 cpp.binary(CppBinaryOperator::equal, lhs_size, cpp.literal(0)),
                                 cpp.binary(CppBinaryOperator::equal, rhs_size, cpp.literal(0))),
                      cpp.block({cpp.return_stmt(cpp.literal(false))})),
                  cpp.variable("auto const",
                               "lhs_address",
                               cpp.reinterpret_cast_expr(address_type, cpp.named("lhs"))),
                  cpp.variable("auto const",
                               "rhs_address",
                               cpp.reinterpret_cast_expr(address_type, cpp.named("rhs"))),
                  cpp.return_stmt(
                      cpp
                          .conditional(cpp.binary(
                                           CppBinaryOperator::less_equal, lhs_address, rhs_address),
                                       cpp.binary(
                                           CppBinaryOperator::less,
                                           cpp.binary(CppBinaryOperator::subtract,
                                                      rhs_address,
                                                      lhs_address),
                                           lhs_size),
                                       cpp.binary(
                                           CppBinaryOperator::less,
                                           cpp.binary(CppBinaryOperator::subtract,
                                                      lhs_address,
                                                      rhs_address),
                                           rhs_size)))}},
        .exception_specification = {.kind = lispb::cpp::FunctionExceptionKind::noexcept_}};
    return cpp.definition(cpp.add_function(function));
}

}

auto lower_module(lispb::cpp::CppIR& cpp,
                  ModuleId const module,
                  EmissionId const emission,
                  Document const& document) -> lispb::cpp::ModuleId {
    auto const& expanded{document.expanded_variants};
    auto const cpp_namespace{document.emissions.cpp_namespace(emission)};
    auto const detail_namespace{document.text(document.modules.name(module)) + "_detail"};
    auto const void_type{cpp.types.std.void_};
    lispb::cpp::Nodes declarations;
    lispb::cpp::Nodes definitions;
    lispb::cpp::Nodes implementation;
    lispb::cpp::FunctionFlags invariant_flags;
    invariant_flags.set_is_noreturn(true);
    lispb::cpp::FunctionDefinition const invariant_failed{
        .name = cpp.name("invariant_failed"),
        .return_type = void_type,
        .implementation = {.kind = lispb::cpp::FunctionImplementationKind::body,
                           .body = {cpp.expr_stmt(cpp.call(cpp.types.std.abort))}},
        .exception_specification = {.kind = lispb::cpp::FunctionExceptionKind::noexcept_},
        .flags = invariant_flags};
    implementation.push_back(cpp.definition(cpp.add_function(invariant_failed)));
    lispb::cpp::FunctionDefinition const require{
        .name = cpp.name("require"),
        .return_type = cpp.types.std.void_,
        .parameters = {cpp.parameter(cpp.types.decorate(cpp.types.std.bool_, "", " const"),
                                     "condition")},
        .implementation =
            {.kind = lispb::cpp::FunctionImplementationKind::body,
             .body = {cpp.if_stmt(
                 cpp.unary(lispb::cpp::UnaryOperator::logical_not, cpp.named("condition")),
                 cpp.block({cpp.expr_stmt(cpp.call(cpp.name("invariant_failed"), {}))}))}},
        .exception_specification = {.kind = lispb::cpp::FunctionExceptionKind::noexcept_}};
    implementation.push_back(cpp.definition(cpp.add_function(require)));
    implementation.push_back(overlap_helper(cpp));

    auto const range{document.modules.expanded_variants(module)};
    auto const end{range.offset + range.count};
    for (auto variant_index{range.offset}; variant_index < end; ++variant_index) {
        auto const id{ExpandedVariantId{variant_index}};
        lispb::cpp::FunctionDefinition const raw_function{
            .name = cpp.name(raw_name(document, id)),
            .return_type = void_type,
            .parameters = parameters(cpp, document, id, true),
            .implementation = {.kind = lispb::cpp::FunctionImplementationKind::body,
                               .body = raw_body(cpp, document, id)},
            .exception_specification = {.kind = lispb::cpp::FunctionExceptionKind::noexcept_}};
        implementation.push_back(cpp.definition(cpp.add_function(raw_function)));

        auto function_parameters{parameters(cpp, document, id, false)};
        lispb::cpp::FunctionDefinition const function{
            .name = cpp.name(document.variants.name(expanded.variant(id))),
            .return_type = void_type,
            .parameters = std::move(function_parameters),
            .implementation = {.kind = lispb::cpp::FunctionImplementationKind::body,
                               .body = public_body(cpp, document, id, detail_namespace)},
            .exception_specification = {.kind = lispb::cpp::FunctionExceptionKind::noexcept_}};
        auto const published{cpp.add_function(function)};
        declarations.push_back(cpp.declaration(published));
        definitions.push_back(cpp.definition(published));
    }

    lispb::cpp::NodeListBuilder header_nodes{cpp};
    header_nodes.add(cpp.include_dependencies(), 2);
    header_nodes.add(cpp.namespace_node(cpp_namespace, declarations));
    auto const header{cpp.files.add({.path = document.emissions.header(emission),
                                     .nodes = header_nodes.build(),
                                     .flags = lispb::cpp::CppFileDefinition::formatted_header})};

    lispb::cpp::NodeListBuilder source_nodes{cpp};
    source_nodes.add(
        cpp.include(document.emissions.header_include(emission), lispb::cpp::IncludeStyle::quoted),
        2);
    source_nodes.add(cpp.include_dependencies());
    source_nodes.new_lines(2)
        .add(cpp.namespace_node(cpp.strings.intern(detail_namespace), implementation), 2)
        .add(cpp.namespace_node(cpp_namespace, definitions));
    auto const source{cpp.files.add({.path = document.emissions.source(emission),
                                     .nodes = source_nodes.build(),
                                     .flags = lispb::cpp::CppFileDefinition::formatted_source})};
    return cpp.modules.append(document.modules.name(module), header, source);
}

}
