#include "soa_api.h"

#include "lowered_soa.h"
#include "lowering_context.h"
#include "lowering_utils.h"
#include "soa_body.h"
#include "soa_receiver.h"
#include <ioj/expected.h>

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_body_layout.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/return_syntax.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/physical_type_use.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class SoaApiLowering : public CppIRBuilder {
  public:
    explicit SoaApiLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    /* **************************************** */
    // Lowering
    /* **************************************** */
    auto soa_row_operations(LoweringContext& ctx,
                            DeclarationHandle schema,
                            SoaReceiver receiver,
                            std::string const& type_name,
                            CppTypeId base) -> CppTypeId {
        if (receiver == SoaReceiver::const_view ||
            has_custom_row_function(ctx, schema, receiver, "set")) {
            return base;
        }
        auto const operations{receiver == SoaReceiver::owner ? "OwnerRowOperations"
                                                             : "ViewRowOperations"};
        return template_type(named_type("ioj::soa_storage_detail::" + std::string{operations},
                                        NameOrigin::global,
                                        {dependency(operations,
                                                    receiver == SoaReceiver::owner
                                                        ? "ioj/single_allocation/operations.h"
                                                        : "ioj/single_allocation/view.h")}),
                             {named_type(type_name), base});
    }
    auto lower_soa_api(LoweringContext& parent_context,
                       DeclarationHandle schema,
                       SoaReceiver const receiver,
                       std::string const& type_name) -> ErrorOr<LoweredSoa> {
        using Result = ErrorOr<LoweredSoa>;

        auto ctx{parent_context.for_declaration(schema)};
        auto const& soas{ctx.declarations.soas};
        auto header{node_list()};
        auto source{node_list()};
        for (auto const alias : ctx.declarations.items(soas.using_declarations[schema])) {
            header.add(raw(std::format("using {};", ctx.text(alias)))).new_lines(1);
        }
        auto append = [&](SchemaRange<FunctionSchemaId> const functions) -> DiagnosticId {
            for (auto const function_id : ctx.declarations.items(functions)) {
                auto const& function_schemas{ctx.declarations.functions};
                auto const row{function_schemas.index(function_id)};
                auto expand_columns_result{
                    expand_columns(ctx,
                                   join_lines(ctx, function_schemas.body_lines[function_id]),
                                   schema,
                                   receiver)};
                if (!expand_columns_result) {
                    return expand_columns_result.error();
                }
                auto const body{(*std::move(expand_columns_result))};
                std::vector<TypeDependencyId> dependencies;
                for (auto const key : ctx.declarations.items(function_schemas.dependencies[row])) {
                    append_type_dependencies(dependencies, ctx.text(key), ctx.types);
                }
                Nodes implementation{raw_parts(body, dependencies)};
                if (auto const appended{function_schemas.append_columns[row]}) {
                    auto const columns{ctx.declarations.items(*appended)};
                    auto const parameters{ctx.declarations.items(function_schemas.parameters[row])};
                    auto const& parameter_schemas{ctx.declarations.parameters};
                    std::string index_name{"row"};
                    while (std::ranges::any_of(parameters, [&](auto parameter_id) {
                        return ctx.text(parameter_schemas.name[parameter_id]) == index_name;
                    })) {
                        index_name += '_';
                    }
                    auto const index{named(index_name)};
                    auto append_body{node_list()};
                    append_body.add(variable("auto const", index_name, this_member_call("num")))
                        .add(expr_stmt(this_member_call("add_defaulted", {literal(1)})));
                    auto const count{columns.size()};
                    for (std::size_t column{}; column < count; ++column) {
                        append_body.add(
                            assignment(subscript(member_call(this_member_call("view"),
                                                             ctx.text(columns[column])),
                                                 index),
                                       named(parameter_schemas.name[parameters[column]])));
                    }
                    auto const return_type{
                        ctx.resolve(function_schemas.trailing_return_type[row].value_or(
                            function_schemas.return_type[row]))};
                    auto const spelling{type_spelling(return_type)};
                    append_body.add(return_stmt(spelling == "auto" || spelling == "decltype(auto)"
                                                    ? index
                                                    : init_list({index}, return_type)));
                    implementation = append_body.build();
                }
                auto lower_schema_function_result{
                    lower_schema_function(ctx, function_id, std::move(implementation), true)};
                if (!lower_schema_function_result) {
                    return lower_schema_function_result.error();
                }
                auto const spec{(*lower_schema_function_result)};
                if (function_schemas.definition_in_source[function_id]) {
                    auto const return_syntax{spec.return_syntax};
                    auto const return_spelling{type_spelling(spec.return_type)};
                    auto const use_trailing_return{return_syntax == ReturnSyntax::direct &&
                                                   return_spelling != "auto" &&
                                                   return_spelling != "decltype(auto)"};
                    auto const published{add_function(spec)};
                    header.add(declaration(published)).new_lines(1);
                    source
                        .add(definition(published,
                                        intern_type(type_name),
                                        use_trailing_return ? ReturnSyntax::trailing
                                                            : return_syntax))
                        .new_lines(2);
                } else {
                    header.add(header_function(add_function(spec))).new_lines(1);
                }
            }
            return {};
        };
        if (receiver == SoaReceiver::owner) {
            if (auto error{append(soas.functions[schema])}; error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }

        } else {
            if (auto error{append(soas.const_view_functions[schema])}; error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }

            if (receiver == SoaReceiver::mutable_view) {
                if (auto error{append(soas.mutable_view_functions[schema])}; error.value) {
                    return ioj::err<Result>(FailureId::make(error));
                }
            }
        }
        return ioj::ok<Result>(LoweredSoa{header.build(), source.build()});
    }
    auto schema_rows(LoweringContext& ctx, DeclarationHandle schema) -> Nodes {
        auto const& soas{ctx.declarations.soas};
        auto const& members{ctx.declarations.soa_members};
        auto result{node_list()};
        if (soas.equivalent_type[schema]) {
            result
                .add(using_declaration(store_text("equivalent_type"),
                                       ctx.resolve(*soas.equivalent_type[schema])))
                .new_lines(1);
            std::vector<Syntax> args;
            for (auto member : ctx.declarations.items(soas.members[schema])) {
                auto const name{ctx.text(members.name[member])};
                args.push_back(subscript(member_call(named("columns"), name), named("index")));
            }
            auto const constructor{soas.equivalent_constructor[schema]};
            auto const value{constructor
                                 ? call(reference_type(intern_type(ctx.text(*constructor))), args)
                                 : init_list(args, named_type("equivalent_type"))};
            FunctionDefinition const function{
                .name = this->name("operator[]"),
                .return_type = named_type("equivalent_type"),
                .return_syntax = ReturnSyntax::trailing,
                .parameters = {parameter("this auto const&", "self"),
                               parameter(std_types().u32, "index")},
                .implementation = {.kind = FunctionImplementationKind::body,
                                   .body = {assertion(binary(BinaryOperator::less,
                                                             named("index"),
                                                             member_call(named("self"), "num"))),
                                            variable("auto const&",
                                                     "columns",
                                                     member_call(named("self"), "view")),
                                            return_stmt(value)}},
                .flags = FunctionDefinition::header_definition};
            result.add(header_function(add_function(function))).new_lines(1);
        }

        auto mapped = [&](auto&& self, DeclarationHandle current) -> bool {
            for (auto member : ctx.declarations.items(soas.members[current])) {
                auto const child{ctx.for_declaration(current).nested_declaration(member)};
                if (!members.equivalent_member[member] || (child.value && !self(self, child))) {
                    return false;
                }
            }
            return soas.equivalent_type[current].has_value();
        };
        if (mapped(mapped, schema)) {
            result
                .add(using_declaration(store_text("writable_equivalent"),
                                       named_type("equivalent_type")))
                .new_lines(1);
            std::vector<Syntax> values;
            auto flatten = [&](auto&& self, DeclarationHandle current, Expr parent) -> void {
                for (auto member : ctx.declarations.items(soas.members[current])) {
                    auto value{member_access(parent, *members.equivalent_member[member])};
                    if (members.equivalent_accessor[member]) {
                        value = call(value);
                    }
                    if (auto const child{ctx.for_declaration(current).nested_declaration(member)};
                        child.value) {
                        self(self, child, value);
                    } else {
                        values.push_back(value);
                    }
                }
            };
            flatten(flatten, schema, named("value"));
            FunctionDefinition const function{
                .name = this->name("equivalent_values"),
                .return_type = intern_type("decltype(auto)"),
                .parameters = {parameter(
                                   decorate_type(named_type("equivalent_type"), "", " const&"),
                                   "value"),
                               parameter("auto&&", "func")},
                .implementation = {.kind = FunctionImplementationKind::body,
                                   .body = {return_stmt(call(this->name("func"), values))}},
                .receiver = FunctionReceiver::static_,
                .flags = FunctionDefinition::header_definition};
            result.add(header_function(add_function(function))).new_lines(1);
        }
        return result.build();
    }
  private:
    /* **************************************** */
    // Construction helpers
    /* **************************************** */
    auto has_custom_row_function(LoweringContext& ctx,
                                 DeclarationHandle schema,
                                 SoaReceiver receiver,
                                 std::string_view name) -> bool {
        auto const& decls{ctx.declarations};
        auto const& soas{decls.soas};
        auto const row{soas.index(schema)};
        auto const functions{receiver == SoaReceiver::owner ? soas.functions[row]
                                                            : soas.mutable_view_functions[row]};
        return std::ranges::any_of(decls.items(functions), [&](auto function_id) {
            return ctx.text(decls.functions.name[function_id]) == name;
        });
    }
    auto expand_columns(LoweringContext& ctx,
                        std::string_view const body,
                        DeclarationHandle schema,
                        SoaReceiver const receiver) -> ErrorOr<std::vector<Syntax>> {
        using Result = ErrorOr<std::vector<Syntax>>;

        std::vector<Syntax> result;
        std::size_t copied{};
        auto append_column = [&](std::size_t const begin,
                                 std::size_t const end,
                                 std::span<std::string const> const path) -> DiagnosticId {
            result.push_back(authored_fragment(body.substr(copied, begin - copied)));
            auto const owner{receiver == SoaReceiver::owner};
            auto column{owner ? call(this->name("view")) : named("this")};
            for (std::size_t index{}; index < path.size(); ++index) {
                column = call(!owner && index == 0 ? pointer_member_access(column, path[index])
                                                   : member_access(column, path[index]));
            }
            result.push_back(column);
            copied = end;
            return {};
        };
        if (auto error{scan_soa_columns(
                ctx.diagnostics,
                body,
                ctx.declarations.strings().view(ctx.declarations.soas.name[schema]),
                append_column)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        result.push_back(authored_fragment(body.substr(copied)));
        return ioj::ok<Result>(std::move(result));
    }
};

} // namespace

auto schema_rows(LoweringContext& ctx, DeclarationHandle schema) -> Nodes {
    return SoaApiLowering{ctx.ir}.schema_rows(ctx, schema);
}
auto soa_row_operations(LoweringContext& ctx,
                        DeclarationHandle schema,
                        SoaReceiver receiver,
                        std::string const& type_name,
                        CppTypeId base) -> CppTypeId {
    return SoaApiLowering{ctx.ir}.soa_row_operations(ctx, schema, receiver, type_name, base);
}
auto lower_soa_api(LoweringContext& ctx,
                   DeclarationHandle schema,
                   SoaReceiver const receiver,
                   std::string const& type_name) -> ErrorOr<LoweredSoa> {
    return SoaApiLowering{ctx.ir}.lower_soa_api(ctx, schema, receiver, type_name);
}

} // namespace lispb::cpp::detail
