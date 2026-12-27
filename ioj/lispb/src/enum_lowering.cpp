#include "declaration_emission.h"
#include "enum_group_predicates.h"
#include "lowering.h"
#include "lowering_context.h"
#include "string_enum_parser.h"

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/enumerator_definition.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/nodes.h>
#include <lispb/cpp/standard_types.h>
#include <lispb/cpp/switches.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class EnumLowering : public CppIRBuilder {
  public:
    explicit EnumLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    /* **************************************** */
    // Lowering
    /* **************************************** */
    auto enum_count_specialization(StandardTypes const& standard,
                                   CppTypeId enum_type,
                                   std::size_t const count) -> NodeId {
        FunctionDefinition const function{
            .name = template_id(this->name("enum_count"), {type_reference(enum_type)}),
            .return_type = standard.size_t,
            .implementation = {.kind = FunctionImplementationKind::body,
                               .body = {return_stmt(literal(count))}},
            .exception_kind = FunctionExceptionKind::noexcept_,
            .flags = FunctionDefinition::nodiscard_constexpr,
            .template_declaration = template_specialization()};
        return add_function(function);
    }

    auto enum_strings_specialization(StandardTypes const& standard,
                                     Diagnostics& diagnostics,
                                     std::string_view qualified,
                                     std::string_view category,
                                     std::span<std::string const> names,
                                     std::span<Syntax const> sparse_keys = {}) -> ErrorOr<NodeId> {
        using Result = ErrorOr<NodeId>;

        std::string blob;
        std::vector<std::size_t> offsets{0};
        auto const offset_count{names.size() + 1};
        offsets.reserve(offset_count);

        for (std::string_view text : names) {
            // Preserve the old null-terminated literal conversion, including embedded nulls.
            text = text.substr(0, text.find('\0'));
            blob += text;
            blob += '\0';
            offsets.push_back(blob.size());
        }

        auto const maximum{offsets.back()};
        if (maximum > std::numeric_limits<std::uint32_t>::max()) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::EnumStringTableExceedsUint32TOffsets>({}));
        }

        auto const bits{maximum <= 255 ? 8 : maximum <= 65535 ? 16 : 32};
        if (!blob.empty()) {
            blob.pop_back();
        }

        auto const literal_value{string_literal(blob)};
        std::vector<Syntax> offset_values;
        auto const count{offsets.size()};

        for (auto const offset : offsets) {
            offset_values.push_back(literal(offset));
        }

        auto const offset_type{standard.integer(bits)};
        auto const offsets_type{
            template_type(standard.array, {offset_type, intern_type(std::to_string(count))})};
        auto initializer{init_list({literal_value, init_list(offset_values, offsets_type)},
                                   named_type("ioj::PackedStrings",
                                              NameOrigin::global,
                                              {store_text("ioj/enum_strings.h")}))};
        if (!sparse_keys.empty()) {
            initializer = init_list({init_list(sparse_keys, standard.array), initializer},
                                    named_type("ioj::SparseEnumStrings",
                                               NameOrigin::global,
                                               {store_text("ioj/enum_strings.h")}));
        }

        auto const variable_id{variable(
            intern_type("auto"),
            template_id(
                this->name("enum_strings"),
                {type_reference(named_type(qualified, NameOrigin::global)),
                 type_reference(named_type("ioj::" + std::string{category}, NameOrigin::global))}),
            initializer,
            {.template_declaration = template_specialization(),
             .flags = VariableOptions::inline_constexpr})};
        return ok<Result>(namespace_node(store_text("ioj"), {variable_id}));
    }

    auto lower_enum(LoweringContext& ctx, TypeId schema) -> ErrorOr<DeclarationEmission> {
        using Result = ErrorOr<DeclarationEmission>;

        auto const& enums{ctx.graph.enums()};
        DeclarationEmission emission;
        auto const qualified{ctx.spelling(schema)};
        auto const enum_type{named_type(qualified.contains("::") ? qualified : "::" + qualified,
                                        NameOrigin::global)};
        auto const row{schema.enumeration().value()};
        auto const helpers{enums.helpers[row]};

        emission.header_prefix.push_back(
            include(store_text("ioj/enum_traits.h"), IncludeStyle::quoted));
        NodeListBuilder decls;
        decls.append({enum_declaration(ctx, schema), enum_parser(ctx, schema)});

        for (auto const helper : helpers) {
            if (helper == lispb::LanguageKeyword::CycleNext ||
                helper == lispb::LanguageKeyword::CyclePrevious) {
                decls.add(enum_cycle(ctx, schema, enum_type, helper));
            }
        }

        decls.append(group_declarations(ctx, schema, enum_type, ctx.graph.name(schema)));
        emission.header = decls.build();
        emission.header_immediate_global = enum_range_declaration(ctx, schema, enum_type);

        if (enums.enum_array[row] || std::ranges::contains(helpers, LanguageKeyword::Traits)) {
            emission.header_global = {
                namespace_node(store_text("ioj"), enum_traits(ctx, schema, enum_type))};
        }

        std::vector<std::uint32_t> dense;
        if (std::ranges::any_of(helpers, is_schema_enum_helper_string_conversion)) {
            auto const values{enums.values(schema)};
            auto const count{values.size()};
            auto const& codes{enums.enumerator_code};
            if (std::ranges::all_of(values, [&](std::uint32_t id) {
                    auto const code{codes[id]};
                    return !code.negative && code.magnitude < count;
                })) {
                dense.resize(count);
                for (auto const id : values) {
                    dense[codes[id].magnitude] = id;
                }
            }
        }

        for (auto const helper : language_keyword_schema_enum_helper_string_conversion_values) {
            if (std::ranges::contains(helpers, helper)) {
                auto const category{helper == lispb::LanguageKeyword::ToString ? "Name"
                                    : helper == lispb::LanguageKeyword::ToDisplayString
                                        ? "Display"
                                        : "Serialized"};
                auto packed_enum_strings_result{packed_enum_strings(ctx, schema, category, dense)};
                RETURN_IF_ERROR(packed_enum_strings_result);
                emission.header_global.push_back(*packed_enum_strings_result);
            }
        }

        if (std::ranges::contains(helpers, LanguageKeyword::Formatter)) {
            emission.header_global.push_back(enum_formatter(ctx, schema));
        }

        return ok<Result>(std::move(emission));
    }

  private:
    /* **************************************** */
    // Construction helpers
    /* **************************************** */
    auto packed_enum_strings(LoweringContext& ctx,
                             TypeId schema,
                             std::string_view category,
                             std::span<std::uint32_t const> dense) -> ErrorOr<NodeId> {

        auto const& enums{ctx.graph.enums()};
        auto const values{enums.values(schema)};

        auto const qualified{ctx.spelling(schema)};
        auto const enum_type{named_type(qualified, NameOrigin::global)};

        std::vector<Syntax> sparse_keys;

        if (dense.empty()) {
            for (auto value : values) {
                sparse_keys.push_back(
                    scope_member(enum_type, pascal_case(ctx.text(enums.enumerator_name[value]))));
            }
        }

        std::vector<std::string> names;
        names.reserve(values.size());

        auto const count{values.size()};
        for (std::size_t i{}; i < count; ++i) {
            auto const value{dense.empty() ? values[i] : dense[i]};
            auto const display{enums.enumerator_display_name[value]};
            if (category == "Serialized") {
                names.push_back(ctx.text(enums.spelling(value)));
            } else if (category == "Display" && display.value) {
                names.push_back(ctx.text(display));
            } else {
                names.push_back(pascal_case(ctx.text(enums.enumerator_name[value])));
            }
        }

        return enum_strings_specialization(ctx.ir.types.standard_types(),
                                           ctx.diagnostics,
                                           qualified,
                                           category,
                                           names,
                                           sparse_keys);
    }

    auto enum_values(LoweringContext& ctx, TypeId schema) -> std::vector<EnumeratorDefinition> {
        auto const& enums{ctx.graph.enums()};
        auto const members{enums.values(schema)};
        std::vector<EnumeratorDefinition> values;
        values.reserve(members.size());

        for (auto const value : members) {
            auto const code{enums.enumerator_code[value]};
            auto const initializer{code.negative ? literal(packed_integer_as_signed(code))
                                                 : literal(code.magnitude)};
            values.push_back(
                {store_text(pascal_case(ctx.text(enums.enumerator_name[value]))), initializer});
        }

        return values;
    }

    auto enum_underlying_type(LoweringContext& ctx, TypeId schema) -> CppTypeId {
        return ctx.ir.types.standard_types().integer(
            ctx.graph.bit_width(schema),
            ctx.graph.enums().signedness[schema.enumeration().value()] != 0);
    }

    auto enum_bit_width_comment(LoweringContext& ctx, TypeId const schema) -> NodeId {
        auto const width{ctx.graph.bit_width(schema)};
        return line_comment(std::format("Logical bit width: {}.", width));
    }

    auto enum_range_declaration(LoweringContext& ctx,
                                TypeId const schema,
                                CppTypeId const enum_type) -> Nodes {
        auto const& enums{ctx.graph.enums()};
        auto const values{enums.values(schema)};
        auto code = [&](std::uint32_t id) { return enums.enumerator_code[id]; };
        auto const first{std::ranges::min(values, {}, code)};
        auto const last{std::ranges::max(values, {}, code)};

        auto const range_type{template_type(
            named_type("ioj::MinMax", NameOrigin::global, {store_text("ioj/min_max.h")}),
            {enum_type})};
        auto enumerator_value = [&](std::uint32_t const value) {
            return scope_member(enum_type,
                                pascal_case(ctx.text(ctx.graph.enums().enumerator_name[value])));
        };

        auto const variable_id{
            variable(range_type,
                     template_id(this->name("enum_range"), {type_reference(enum_type)}),
                     init_list({enumerator_value(first), enumerator_value(last)}),
                     {.template_declaration = template_specialization(),
                      .flags = VariableOptions::inline_constexpr})};
        return {namespace_node(store_text("ioj"), {variable_id})};
    }

    auto group_declarations(LoweringContext& ctx,
                            TypeId const schema,
                            CppTypeId const enum_type,
                            StringId const enum_name) -> Nodes {
        auto const& standard{ctx.ir.types.standard_types()};
        auto const& enums{ctx.graph.enums()};
        auto const row{schema.enumeration().value()};
        auto const values{enums.values(schema)};
        std::vector<StringId> groups;
        for (auto value : values) {
            for (auto group : enums.enumerator_groups[value]) {
                if (!std::ranges::contains(groups, group)) {
                    groups.push_back(group);
                }
            }
        }

        NodeListBuilder result;
        auto const unsigned_storage{!enums.signedness[row]};

        auto code = [&](std::uint32_t id) { return enums.enumerator_code[id]; };
        auto member = [&](std::uint32_t id) {
            return scope_member(enum_type, pascal_case(ctx.text(enums.enumerator_name[id])));
        };

        for (auto group : groups) {
            auto const members{enums.distinct_members(schema, group)};
            std::vector<Syntax> array_values;
            for (auto value : values) {
                if (std::ranges::contains(enums.enumerator_groups[value], group)) {
                    array_values.push_back(member(value));
                }
            }

            auto const array_name{std::format(
                "{}_{}_values", snake_case(ctx.text(enum_name)), snake_case(ctx.text(group)))};
            auto const array_type{template_type(
                standard.array, {type_reference(enum_type), literal(array_values.size())})};
            result.add(variable(array_type,
                                this->name(array_name),
                                init_list(array_values),
                                {.flags = VariableOptions::inline_constexpr}));

            if (std::ranges::contains(enums.contiguous_groups[row], group)) {
                auto const range_type{
                    template_type(named_type("ioj::EnumeratorRange",
                                             NameOrigin::global,
                                             {store_text("ioj/enumerator_range.h")}),
                                  {enum_type})};
                auto const range_name{std::format(
                    "{}_{}_range", snake_case(ctx.text(enum_name)), snake_case(ctx.text(group)))};
                result.add(variable(range_type,
                                    this->name(range_name),
                                    init_list({member(members.front()), member(members.back())}),
                                    {.flags = VariableOptions::inline_constexpr}));
            }

            Nodes body;
            auto const predicates{enum_group_predicates(
                ctx.ir,
                named("value"),
                std::span{members},
                member,
                [&](auto left, auto right) { return consecutive(code(left), code(right)); },
                [&](auto id) { return unsigned_storage && code(id).magnitude == 0; })};

            if (predicates.size() > 4) {
                std::vector<SwitchCase> cases;

                for (auto const id : members) {
                    auto const body_block{id == members.back()
                                              ? save_nodes({return_stmt(literal(true))})
                                              : save_nodes({})};
                    cases.push_back({member(id), body_block, false});
                }

                cases.push_back({Expr{}, save_nodes({return_stmt(literal(false))}), false});
                body = {switch_stmt(named("value"), cases)};
            } else {
                auto predicate{predicates.front()};
                auto const count{predicates.size()};

                for (std::size_t index{1}; index < count; ++index) {
                    predicate = binary(BinaryOperator::LogicalOr, predicate, predicates[index]);
                }

                body.push_back(return_stmt(predicate));
            }

            result.add(add_function(
                {.name = this->name("is_" + snake_case(ctx.text(group))),
                 .return_type = standard.bool_,
                 .parameters = {parameter(decorate_type(enum_type, "", " const"), "value")},
                 .implementation = {.kind = FunctionImplementationKind::body, .body = body},
                 .exception_kind = FunctionExceptionKind::noexcept_,
                 .flags = FunctionDefinition::nodiscard_constexpr}));
        }

        return result.build();
    }

    auto enum_declaration(LoweringContext& ctx, TypeId const schema) -> Nodes {
        auto const& enums{ctx.graph.enums()};
        NodeListBuilder decls;
        decls.add(enum_bit_width_comment(ctx, schema));

        auto const row{schema.enumeration().value()};
        if (auto const description{enums.description[row]}) {
            decls.add(line_comment(ctx.text(*description)));
        }

        decls.add(enumeration(store_text(pascal_case(ctx.text(ctx.graph.name(schema)))),
                              enum_underlying_type(ctx, schema),
                              enum_values(ctx, schema)));
        auto const helpers{enums.helpers[row]};

        for (auto const helper : language_keyword_schema_enum_helper_string_conversion_values) {
            if (std::ranges::contains(helpers, helper)) {
                auto const name{helper == lispb::LanguageKeyword::ToString ? "to_string"
                                : helper == lispb::LanguageKeyword::ToDisplayString
                                    ? "to_display_string"
                                    : "to_serialized_string"};
                decls.add(using_import(
                    named_type(std::format("ioj::{}", name), {store_text("ioj/enum_strings.h")})));
            }
        }

        return decls.build();
    }

    auto enum_parser(LoweringContext& ctx, TypeId const schema) -> Nodes {
        auto const& enums{ctx.graph.enums()};
        auto const logical_name{ctx.text(ctx.graph.name(schema))};
        auto const name{pascal_case(logical_name)};
        auto const snake_name{snake_case(logical_name)};
        auto const helpers{enums.helpers[schema.enumeration().value()]};

        NodeListBuilder parsers;
        if (!std::ranges::contains(helpers, LanguageKeyword::TryParseSerialized)) {
            return {};
        }

        std::vector<StringEnumEntry> entries;
        bool indexed{true};

        for (auto const value : enums.values(schema)) {
            auto const code{enums.enumerator_code[value]};
            auto const value_name{pascal_case(ctx.text(enums.enumerator_name[value]))};
            auto key{ctx.text(enums.enumerator_serialized_name[value])};
            indexed = indexed && code == SignedMagnitude{entries.size()};
            entries.push_back({std::move(key), scope_member(named_type(name), value_name)});
        }

        parsers.add(lower_string_enum_parser(
            ctx, "try_parse_serialized_" + snake_name, name, "value", entries, indexed));
        return parsers.build();
    }

    auto enum_cycle(LoweringContext& ctx,
                    TypeId const schema,
                    CppTypeId const enum_type,
                    lispb::LanguageKeyword helper) -> NodeId {
        auto const& enums{ctx.graph.enums()};
        auto const values{enums.values(schema)};
        auto enumerator = [&](std::size_t index) {
            return scope_member(enum_type,
                                pascal_case(ctx.text(enums.enumerator_name[values[index]])));
        };
        std::vector<SwitchCase> cases;
        auto const count{values.size()};
        auto const step{helper == lispb::LanguageKeyword::CycleNext ? 1u : count - 1};

        for (std::size_t index{}; index < count; ++index) {
            cases.push_back(
                {enumerator(index), save_nodes({return_stmt(enumerator((index + step) % count))})});
        }

        cases.push_back(
            {Expr{}, save_nodes({assertion(literal(false)), return_stmt(named("value"))})});
        FunctionDefinition const function{
            .name =
                name(helper == lispb::LanguageKeyword::CycleNext ? "cycle_next" : "cycle_previous"),
            .return_type = enum_type,
            .parameters = {parameter(decorate_type(enum_type, "", " const"), "value")},
            .implementation = {.kind = FunctionImplementationKind::body,
                               .body = {switch_stmt(named("value"), cases)}},
            .exception_kind = FunctionExceptionKind::noexcept_,
            .flags = FunctionDefinition::nodiscard_constexpr};
        return add_function(function);
    }

    auto enum_traits(LoweringContext& ctx, TypeId schema, CppTypeId const enum_type) -> Nodes {
        auto const& standard{ctx.ir.types.standard_types()};
        auto const& enums{ctx.graph.enums()};
        auto const members{enums.values(schema)};
        NodeListBuilder result;

        auto const row{schema.enumeration().value()};
        if (std::ranges::contains(enums.helpers[row], lispb::LanguageKeyword::Traits)) {
            std::vector<Syntax> values;
            values.reserve(members.size());

            for (auto const value : members) {
                values.push_back(
                    scope_member(enum_type, pascal_case(ctx.text(enums.enumerator_name[value]))));
            }

            auto const traits{add_record(
                {.name = template_id(this->name("EnumTraits"), {type_reference(enum_type)}),
                 .children = {
                     constexpr_member(standard.array, store_text("values"), init_list(values))},
                 .template_declaration = template_specialization()})};
            result.add(traits);
        }

        if (enums.enum_array[row]) {
            result.add(enum_count_specialization(standard, enum_type, members.size()));
        }

        return result.build();
    }

    auto enum_formatter(LoweringContext& ctx, TypeId schema) -> NodeId {
        auto const enum_type{named_type("::" + ctx.spelling(schema), NameOrigin::global)};
        auto const formatter{
            add_record({.name = template_id(this->name("formatter"), {type_reference(enum_type)}),
                        .children = {},
                        .bases = {template_type(named_type("ioj::EnumFormatter",
                                                           NameOrigin::global,
                                                           {store_text("ioj/enum_formatter.h")}),
                                                {enum_type})},
                        .template_declaration = template_specialization()})};
        return namespace_node(store_text("std"), {formatter});
    }
};

} // namespace

auto lower_enum(LoweringContext& ctx, TypeId schema) -> ErrorOr<DeclarationEmission> {
    return EnumLowering{ctx.ir}.lower_enum(ctx, schema);
}

} // namespace lispb::cpp::detail
