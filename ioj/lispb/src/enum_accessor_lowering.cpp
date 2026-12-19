#include "enum_accessor_lowering.h"

#include "lowering_context.h"

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/enums.h>
#include <lispb/semantic_model.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <ranges>
#include <string>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class EnumAccessorLowering : public CppIRBuilder {
  public:
    EnumAccessorLowering(CppIR& ir, bool packed)
        : CppIRBuilder{ir}
        , packed_{packed} {}

    auto emit(LoweringContext& ctx, TypeId record, std::span<CppTypeId const> types) -> Nodes {
        auto const& graph{ctx.graph};
        auto const& fields{graph.records.fields[record]};
        auto const& groups{fields.accessors};
        if (groups.empty()) {
            return {};
        }

        auto const& layout{graph.bit_layout(record)};
        auto const& members{ctx.semantic.children};
        std::vector<CppTypeId> values(fields.direct.size());

        for (auto const& [key, group] : groups) {
            for (auto const& field : group.fields) {
                auto& value{values[field.position]};
                value = types[packed_ ? layout.members.at(field.member).offset : field.position];

                if (packed_ && members.count[field.member]) {
                    value = template_type(
                        std_types().array,
                        {value,
                         intern_type(std::to_string(layout.members.at(field.member).count))});
                }
            }
        }

        NodeListBuilder functions;

        for (auto setter : {false, true}) {
            functions.add(keyed_function(ctx, groups, layout, values, setter));
        }

        for (auto const& [key, group] : groups) {
            auto const value{values[group.fields.front().position]};
            if (std::ranges::all_of(group.fields, [&](auto const& field) {
                    return type_spelling(values[field.position]) == type_spelling(value);
                })) {
                for (auto setter : {false, true}) {
                    functions.add(runtime_function(ctx, group, value, setter));
                }
            }
        }

        return functions.build();
    }

  private:
    auto matches(CppTypeId type) -> Expr {
        return reference(type_reference(template_type(std_types().same_as,
                                                      {intern_type("decltype(Key)"), type})),
                         std_types().bool_);
    }

    auto receiver(bool setter) -> Expr {
        return setter || packed_ ? named("self")
                                 : static_cast_expr(intern_type("decltype(self)&&"), named("self"));
    }

    auto forwarded_value() -> Expr {
        return static_cast_expr(intern_type("decltype(value)&&"), named("value"));
    }

    auto function(bool setter) -> FunctionDefinition {
        FunctionDefinition result{.name = name(setter ? "set" : "get"),
                                  .return_type =
                                      setter ? std_types().void_ : intern_type("decltype(auto)"),
                                  .parameters = {parameter(setter    ? "this auto&"
                                                           : packed_ ? "this auto const&"
                                                                     : "this auto&&",
                                                           "self")},
                                  .implementation = {.kind = FunctionImplementationKind::body},
                                  .flags = FunctionDefinition::constexpr_function};
        return result;
    }

    auto access(LoweringContext& ctx,
                BitLayout const& layout,
                Accessor const& field,
                CppTypeId value_type,
                bool setter) -> ioj::IndexSpan {
        auto const& members{ctx.semantic.children};
        if (!packed_) {
            auto const member{member_access(receiver(setter), members.name[field.member])};
            return save_nodes({setter ? assignment(member, forwarded_value())
                                      : return_stmt(parenthesized(member))});
        }

        auto const read = [&](StringId element) {
            return call(member_name(named("self"), element), {});
        };

        auto const write = [&](StringId element, Expr value) {
            auto const setter_name{std::string{"set_"} + std::string{type_strings().view(element)}};
            return expr_stmt(call(member_name(named("self"), setter_name), {value}));
        };

        auto const placements{layout.elements(layout.members.at(field.member))};
        if (!members.count[field.member]) {
            auto const name{store_text(placements.front().path)};
            return save_nodes({setter ? write(name, forwarded_value()) : return_stmt(read(name))});
        }

        Nodes body;
        std::vector<Syntax> elements;

        if (setter) {
            auto const array_ref{decorate_type(value_type, "", " const&")};
            body.push_back(variable(
                "auto const&", "array_value", static_cast_expr(array_ref, forwarded_value())));
        }

        std::uint64_t index{};

        for (auto const& placement : placements) {
            auto const element{store_text(placement.path)};
            if (setter) {
                body.push_back(write(element, subscript(named("array_value"), literal(index++))));
            } else {
                elements.push_back(read(element));
            }
        }

        if (!setter) {
            body.push_back(return_stmt(init_list(elements, value_type)));
        }

        return save_nodes(body);
    }

    auto keyed_function(LoweringContext& ctx,
                        auto const& groups,
                        BitLayout const& layout,
                        std::span<CppTypeId const> member_types,
                        bool setter) -> NodeId {
        auto result{function(setter)};
        result.template_declaration = template_declaration(
            {value_template_parameter(intern_type("auto"), store_text("Key"))});

        if (setter) {
            result.parameters.push_back(parameter("auto&&", "value"));
        }

        auto const unsupported{
            static_assertion(literal(false), store_text("Unsupported enum accessor key"))};
        auto types{unsupported};

        for (auto const& [key, group] : groups | std::views::reverse) {
            auto const type{
                ctx.resolve(ctx.semantic.children.enum_accessor[group.fields.front().member])};
            auto values{unsupported};

            for (auto const& field : group.fields | std::views::reverse) {
                auto const equal{
                    binary(BinaryOperator::equal,
                           named("Key"),
                           scope_member(type, ctx.graph.enums.enumerator_name[field.enumerator]))};
                values = if_stmt(equal,
                                 access(ctx, layout, field, member_types[field.position], setter),
                                 save_nodes({values}),
                                 true);
            }

            if (groups.size() == 1) {
                result.requires_clause = matches(type);
                result.implementation.body = {values};
            } else {
                types = if_stmt(matches(type), save_nodes({values}), save_nodes({types}), true);
            }
        }

        if (groups.size() > 1) {
            result.implementation.body = {types};
        }

        return add_function(result);
    }

    auto runtime_function(LoweringContext& ctx,
                          AccessorGroup const& group,
                          CppTypeId value,
                          bool setter) -> NodeId {
        auto const type{
            ctx.resolve(ctx.semantic.children.enum_accessor[group.fields.front().member])};
        auto result{function(setter)};
        result.parameters.push_back(parameter(type, "key"));

        if (setter) {
            result.parameters.push_back(parameter(value, "value"));
        }

        std::vector<SwitchCaseId> cases;

        for (auto const& field : group.fields) {
            auto const key{scope_member(type, ctx.graph.enums.enumerator_name[field.enumerator])};
            auto const callee{
                member_name(receiver(setter), setter ? "template set" : "template get")};
            auto const invoke{setter ? template_call(callee, {key}, {forwarded_value()})
                                     : template_call(callee, {key}, {})};
            cases.push_back(switch_case(key, save_nodes({return_stmt(invoke)}), false));
        }

        cases.push_back(
            switch_case({},
                        save_nodes({assertion(binary(BinaryOperator::logical_and,
                                                     literal(false),
                                                     string_literal("Unmapped enum accessor key"))),
                                    expr_stmt(call(std_types().unreachable))}),
                        false));
        result.implementation.body = {switch_stmt(named("key"), cases)};

        return add_function(result);
    }

    std::uint8_t packed_;
};
}

auto lower_enum_accessors(LoweringContext& context, TypeId record, std::span<CppTypeId const> types)
    -> Nodes {
    return EnumAccessorLowering{context.ir, context.output.packed.contains(record)}.emit(
        context, record, types);
}
}
