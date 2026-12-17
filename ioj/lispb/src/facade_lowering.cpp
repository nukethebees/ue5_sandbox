#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"
#include <ioj/enum_traits.h>
#include <ioj/expected.h>

#include <lispb/cpp/access_indentation.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_flags.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/nodes.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/facade_method_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/parameter_schemas.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/strings.h>

#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class FacadeLowering : public CppIRBuilder {
  public:
    explicit FacadeLowering(CppIR& ir)
        : CppIRBuilder{ir} {}
    auto lower_facade(LoweringContext& ctx, DeclarationHandle facade)
        -> ErrorOr<DeclarationEmission> {
        using Result = ErrorOr<DeclarationEmission>;

        auto const& facades{ctx.declarations.facades};
        auto const& method_schemas{ctx.declarations.facade_methods};
        auto const& parameter_schemas{ctx.declarations.parameters};
        auto const row{facades.index(facade)};
        auto const& decls{ctx.declarations};
        auto const target_type{ctx.resolve(facades.target_type[row])};
        auto const definitions_in_source{facades.definitions_in_source[row]};
        auto const reference_target{facades.reference_target[row]};
        auto const target_name{facades.target_member_name[row]};
        auto const flags{definitions_in_source ? FunctionFlags{}
                                               : FunctionDefinition::inline_header_definition};
        FunctionDefinition const binding{
            .name = this->name(reference_target ? facades.name[row] : store_text("bind")),
            .return_type = reference_target ? CppTypeId{} : std_types().void_,
            .kind = reference_target ? FunctionKind::constructor : FunctionKind::ordinary,
            .parameters = {parameter(decorate_type(target_type, "", "&"), "new_target")},
            .implementation =
                reference_target
                    ? FunctionImplementation{.kind = FunctionImplementationKind::body,
                                             .initializers = {member_initializer(
                                                 target_name, named("new_target"))}}
                    : FunctionImplementation{.kind = FunctionImplementationKind::body,
                                             .body = {assignment(named(target_name),
                                                                 unary(UnaryOperator::address_of,
                                                                       named("new_target")))}},
            .flags = flags};
        std::vector<FunctionId> methods;
        for (auto const method : decls.items(facades.methods[row])) {
            auto const method_row{method_schemas.index(method)};
            std::vector<FunctionParameterId> parameters;
            std::vector<Syntax> arguments;
            for (auto const parameter_id : decls.items(method_schemas.parameters[method_row])) {
                auto const parameter_row{parameter_schemas.index(parameter_id)};
                auto type{ctx.resolve(parameter_schemas.type[parameter_row])};
                auto const forwarding{type_spelling(type) == "auto&&"};
                auto const is_pack{parameter_schemas.is_pack[parameter_row]};
                if (is_pack) {
                    type = decorate_type(type, "", "...");
                }
                auto const name{parameter_schemas.name[parameter_row]};
                Syntax default_syntax{};
                if (parameter_schemas.default_value[parameter_row]) {
                    auto lower_initializer_result{lower_initializer(
                        ctx, *parameter_schemas.default_value[parameter_row], type)};
                    if (!lower_initializer_result) {
                        return ioj::err<Result>(lower_initializer_result.error());
                    }
                    default_syntax = (*lower_initializer_result);
                }
                parameters.push_back(parameter(type, name, default_syntax));
                auto argument{named(name)};
                if (forwarding) {
                    argument = template_call(type_reference(std_types().forward),
                                             {type_reference(decltype_type(argument))},
                                             {argument});
                }
                arguments.push_back(is_pack ? pack_expansion(argument) : Syntax{argument});
            }
            std::vector<TypeDependencyId> validation_dependencies;
            for (auto const key : decls.items(facades.validation_dependencies[row])) {
                append_type_dependencies(validation_dependencies, ctx.text(key), ctx.types);
            }
            auto body{node_list()};
            if (!facades.validation_lines[row].empty()) {
                body.add(raw_lines(decls.items(facades.validation_lines[row])));
            }
            auto const target{named(target_name)};
            auto const method_name{
                method_schemas.target_name[method_row].value_or(method_schemas.name[method_row])};
            auto object{target};
            auto path{ctx.text(method_name)};
            bool pointer{!reference_target};
            for (auto separator{path.find('.')}; separator != std::string::npos;
                 separator = path.find('.')) {
                auto const component{path.substr(0, separator)};
                object = pointer ? pointer_member_access(object, component)
                                 : member_access(object, component);
                path.erase(0, separator + 1);
                pointer = false;
            }
            auto const call_expr{call(member_name(object, path, pointer), arguments)};
            auto const return_type{ctx.resolve(method_schemas.return_type[method_row])};
            if (type_spelling(return_type) == "void") {
                body.add(expr_stmt(call_expr, std::move(validation_dependencies)));
            } else {
                body.add(return_stmt(call_expr, std::move(validation_dependencies)));
            }
            FunctionDefinition const function{
                .name = this->name(method_schemas.name[method_row]),
                .return_type = return_type,
                .parameters = std::move(parameters),
                .implementation = {.kind = FunctionImplementationKind::body, .body = body.build()},
                .exception_specification = {.kind =
                                                method_schemas.is_noexcept[method_row]
                                                    ? FunctionExceptionKind::noexcept_
                                                    : FunctionExceptionKind::potentially_throwing},
                .receiver = method_schemas.is_const[method_row] ? FunctionReceiver::const_
                                                                : FunctionReceiver::unqualified,
                .flags = flags};
            methods.push_back(add_function(function));
        }

        auto const binding_id{add_function(binding)};
        auto public_nodes{node_list()};
        auto protected_nodes{node_list()};
        auto private_nodes{node_list()};
        auto section = [&](lispb::LanguageKeyword visibility) -> NodeListBuilder& {
            switch (visibility) {
                case lispb::LanguageKeyword::public_:
                    return public_nodes;
                case lispb::LanguageKeyword::protected_:
                    return protected_nodes;
                case lispb::LanguageKeyword::private_:
                    return private_nodes;
                default:
                    std::unreachable();
            }
        };
        auto add_method = [&](lispb::LanguageKeyword visibility, FunctionId spec) {
            section(visibility).add(header_function(spec), 2);
        };
        add_method(facades.bind_access[row], binding_id);
        auto const schemas{decls.items(facades.methods[row])};
        auto const count{methods.size()};
        for (std::size_t i{}; i < count; ++i) {
            add_method(method_schemas.access[schemas[i]].value_or(facades.method_access[row]),
                       methods[i]);
        }
        std::vector<StringId> friend_names;
        for (auto const friend_name : decls.items(facades.friends[row])) {
            friend_names.push_back(store_text(ctx.text(friend_name)));
        }
        if (!friend_names.empty()) {
            private_nodes.add(friend_declaration(friend_names, facades.friend_kind[row]), 1);
        }
        auto class_nodes{node_list()};
        std::optional<lispb::LanguageKeyword> last_access;
        for (auto const visibility : language_keyword_cpp_access_values) {
            auto const nodes{section(visibility).build()};
            if (!nodes.empty()) {
                class_nodes.add(access(visibility, AccessIndentation::normal), 1).append(nodes);
                last_access = visibility;
            }
        }
        if (last_access != facades.target_access[row]) {
            class_nodes.add(access(facades.target_access[row], AccessIndentation::normal), 1);
        }
        class_nodes.add(reference_target
                            ? instance_member(decorate_type(target_type, "", "&"), target_name)
                            : instance_member(decorate_type(target_type, "", "*"),
                                              target_name,
                                              literal(nullptr)));

        auto const declaration_node{
            add_record({.name = this->name(facades.name[row]),
                        .kind = lispb::LanguageKeyword::class_,
                        .children = class_nodes.build(),
                        .export_specifier = facades.export_specifier[row]})};
        auto definitions{node_list()};
        if (definitions_in_source) {
            auto const owner{intern_type(ctx.text(facades.name[row]))};
            definitions.add(definition(binding_id, owner));
            for (auto const method : methods) {
                definitions.new_lines(2).add(definition(method, owner));
            }
        }
        return ioj::ok<Result>(DeclarationEmission{.header = {std::move(declaration_node)},
                                                   .source = definitions.build()});
    }
};

} // namespace

auto lower_facade(LoweringContext& ctx, DeclarationHandle facade) -> ErrorOr<DeclarationEmission> {
    return FacadeLowering{ctx.ir}.lower_facade(ctx, facade);
}

} // namespace lispb::cpp::detail
