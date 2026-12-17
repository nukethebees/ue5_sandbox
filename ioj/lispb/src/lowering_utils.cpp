#include "lowering_utils.h"

#include "lowering_context.h"
#include <ioj/expected.h>

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_flags.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/function_trailing_return_placement.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/return_syntax.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/parameter_schemas.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/strings.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
auto join_lines(LoweringContext const& ctx, SchemaRange<StringId> values) -> std::string {
    std::string result;
    bool first{true};
    for (auto const value : ctx.declarations.items(values)) {
        if (!first) {
            result += '\n';
        }
        result += ctx.declarations.strings().view(value);
        first = false;
    }
    return result;
}

auto source_include(LoweringContext const& ctx, ModuleSettingsId settings) -> std::string {
    return module_include_path(ctx.text(ctx.declarations.module_settings_store.header[settings]));
}

void append_type_dependencies(std::vector<TypeDependencyId>& result,
                              std::string const& key,
                              TypeRegistry const& types) {
    auto const found{types.find(key)};
    auto const dependencies{
        types.cpp_types.dependencies(types.registered.cpp_type[types.registered.index(*found)])};
    result.insert(result.end(), dependencies.begin(), dependencies.end());
}

namespace {

class FunctionLowering : public CppIRBuilder {
  public:
    explicit FunctionLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    /* **************************************** */
    // Lowering
    /* **************************************** */
    auto lower_member_type(LoweringContext& ctx, ChildOccurrenceId member) -> CppTypeId {
        auto const& members{ctx.declarations.child_occurrences};
        auto const row{members.index(member)};
        auto const element{ctx.resolve(members.type[row])};
        auto const count{members.count[row]};
        if (!count) {
            return element;
        }
        return template_type(std_types().array, {element, intern_type(std::to_string(*count))});
    }
    auto lower_schema_function(LoweringContext& ctx,
                               FunctionSchemaId schema,
                               std::optional<Nodes> body,
                               bool inline_header_definition) -> ErrorOr<FunctionDefinition> {
        using Result = ErrorOr<FunctionDefinition>;

        auto const& decls{ctx.declarations};
        auto const& functions{decls.functions};
        auto const& parameter_schemas{decls.parameters};
        auto const row{functions.index(schema)};
        std::vector<FunctionParameterId> parameters;
        for (auto const parameter_id : decls.items(functions.parameters[schema])) {
            auto const default_value{parameter_schemas.default_value[parameter_id]};
            auto type{ctx.resolve(parameter_schemas.type[parameter_id])};
            if (parameter_schemas.is_pack[parameter_id]) {
                type = decorate_type(type, "", "...");
            }
            Syntax default_syntax{};
            if (default_value) {
                auto lower_initializer_result{lower_initializer(ctx, *default_value, type)};
                if (!lower_initializer_result) {
                    return ioj::err<Result>(lower_initializer_result.error());
                }
                default_syntax = (*lower_initializer_result);
            }
            parameters.push_back(
                parameter(type, parameter_schemas.name[parameter_id], default_syntax));
        }
        std::vector<TypeDependencyId> dependencies;
        for (auto const key : decls.items(functions.dependencies[schema])) {
            append_type_dependencies(dependencies, ctx.text(key), ctx.types);
        }
        auto const define_in_header{!functions.definition_in_source[row] &&
                                    (functions.is_inline[row] ||
                                     !functions.body_lines[row].empty() ||
                                     functions.append_columns[row].has_value())};
        auto const trailing{functions.trailing_return_type[row]};
        auto const return_type{ctx.resolve(trailing.value_or(functions.return_type[row]))};
        auto const template_parameters{functions.template_parameters[row]};
        auto const constraint{functions.requires_clause[row]};
        FunctionFlags flags;
        flags.set_is_constexpr(functions.is_constexpr[schema] != 0);
        flags.set_is_inline(inline_header_definition && !functions.definition_in_source[row]
                                ? define_in_header
                                : functions.is_inline[schema] != 0);
        flags.set_is_nodiscard(functions.is_nodiscard[schema] != 0);
        flags.set_define_in_header(define_in_header);

        return ioj::ok<Result>(FunctionDefinition{
            .name = this->name(functions.name[row]),
            .return_type = return_type,
            .return_syntax = trailing ? ReturnSyntax::trailing : ReturnSyntax::direct,
            .parameters = std::move(parameters),
            .implementation = {.kind = FunctionImplementationKind::body,
                               .body =
                                   body ? std::move(*body)
                                        : Nodes{raw_lines(decls.items(functions.body_lines[schema]),
                                                          dependencies)}},
            .exception_specification = {.kind = functions.is_noexcept[row]
                                                  ? FunctionExceptionKind::noexcept_
                                                  : FunctionExceptionKind::potentially_throwing},
            .receiver = functions.is_static[row] ? FunctionReceiver::static_
                      : functions.is_const[row]  ? FunctionReceiver::const_
                                                 : FunctionReceiver::unqualified,
            .flags = flags,
            .template_declaration =
                template_parameters ? raw_template_declaration(*template_parameters) : TemplateId{},
            .requires_clause = constraint ? raw_expr(std_types().bool_, *constraint) : Expr{}});
    }
};

} // namespace

auto lower_initializer(LoweringContext& ctx, SchemaInitializer initializer, CppTypeId destination)
    -> ErrorOr<Syntax> {
    using Result = ErrorOr<Syntax>;

    auto& ir{ctx.ir};
    auto const& values{ctx.declarations.initializers};
    auto const index{initializer.index};
    switch (initializer.kind) {
        case InitializerKind::absent:
            std::unreachable();
        case InitializerKind::integer: {
            auto const integer{values.integers[index]};
            if (integer.negative) {
                auto const value{packed_integer_as_signed(integer)};
                if (!value) {
                    return ioj::err<Result>(
                        ctx.diagnostics.add<DiagnosticKind::cpp_initializer_is_below_int64_min>(
                            {}));
                }
                return ioj::ok<Result>(ir.literal(*value));
            }
            if (integer.magnitude <= std::numeric_limits<int>::max()) {
                return ioj::ok<Result>(ir.literal(static_cast<int>(integer.magnitude)));
            }
            return ioj::ok<Result>(ir.literal(integer.magnitude));
        }
        case InitializerKind::float32:
            return ioj::ok<Result>(ir.literal(values.float32_values[index]));
        case InitializerKind::float64:
            if (ir.types.spelling(destination) == "float") {
                return ioj::ok<Result>(
                    ir.literal(static_cast<float>(values.float64_values[index])));
            }
            return ioj::ok<Result>(ir.literal(values.float64_values[index]));
        case InitializerKind::boolean:
            return ioj::ok<Result>(ir.literal(index != 0));
        case InitializerKind::string:
            return ioj::ok<Result>(ir.string_literal(values.texts[index]));
        case InitializerKind::type_default:
            return ioj::ok<Result>(ir.init_list({}));
        case InitializerKind::target:
            return ioj::ok<Result>(ir.authored_fragment(values.texts[index]));
    }
    std::unreachable();
}

auto lower_member_type(LoweringContext& ctx, ChildOccurrenceId member) -> CppTypeId {
    return FunctionLowering{ctx.ir}.lower_member_type(ctx, member);
}

auto lower_schema_function(LoweringContext& ctx,
                           FunctionSchemaId schema,
                           std::optional<Nodes> body,
                           bool inline_header_definition) -> ErrorOr<FunctionDefinition> {
    return FunctionLowering{ctx.ir}.lower_schema_function(
        ctx, schema, std::move(body), inline_header_definition);
}

} // namespace lispb::cpp::detail
