#include "declaration_emission.h"
#include "enum_group_predicates.h"
#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"
#include "string_enum_parser.h"

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/nodes.h>
#include <lispb/cpp/return_syntax.h>
#include <lispb/declaration_indices.h>
#include <lispb/diagnostics.h>
#include <lispb/enumerators.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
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
    auto enum_count_specialization(CppTypeId enum_type, std::size_t const count) -> NodeId {
        FunctionDefinition const function{
            .name = template_id(this->name("enum_count"), {type_reference(enum_type)}),
            .return_type = std_types().size_t,
            .return_syntax = ReturnSyntax::trailing,
            .implementation = {.kind = FunctionImplementationKind::body,
                               .body = {return_stmt(literal(count))}},
            .exception_specification = {.kind = FunctionExceptionKind::noexcept_},
            .flags = FunctionDefinition::nodiscard_constexpr_header_definition,
            .template_declaration = template_specialization()};
        return header_function(add_function(function));
    }

    auto enum_strings_specialization(Diagnostics& diagnostics,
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
                diagnostics.add<DiagnosticKind::enum_string_table_exceeds_uint32_t_offsets>({}));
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

        auto const offset_type{std_types().integer(bits)};
        auto const offsets_type{
            template_type(std_types().array, {offset_type, intern_type(std::to_string(count))})};
        auto initializer{
            init_list({literal_value, init_list(offset_values, offsets_type)},
                      named_type("ioj::PackedStrings",
                                 NameOrigin::global,
                                 {dependency("ioj::PackedStrings", "ioj/enum_strings.h")}))};
        if (!sparse_keys.empty()) {
            initializer =
                init_list({init_list(sparse_keys, std_types().array), initializer},
                          named_type("ioj::SparseEnumStrings",
                                     NameOrigin::global,
                                     {dependency("ioj::SparseEnumStrings", "ioj/enum_strings.h")}));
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

        auto const& enums{ctx.graph.enums};
        DeclarationEmission emission;
        auto const qualified{ctx.spelling(schema)};
        auto const enum_type{named_type(qualified.contains("::") ? qualified : "::" + qualified,
                                        NameOrigin::global)};
        auto const helpers{enums.helpers[schema]};

        emission.header_prefix.push_back(
            include(store_text("ioj/enum_traits.h"), IncludeStyle::quoted));
        auto decls{node_list()};
        decls.append({enum_declaration(ctx, schema), enum_parser(ctx, schema)});

        for (auto const helper : helpers) {
            if (helper == lispb::LanguageKeyword::cycle_next ||
                helper == lispb::LanguageKeyword::cycle_previous) {
                decls.add(enum_cycle(ctx, schema, enum_type, helper), 2);
            }
        }

        decls.append(group_declarations(ctx, schema, enum_type, ctx.graph.name(schema)));
        emission.header = decls.build();
        emission.header_immediate_global = enum_range_declaration(ctx, schema, enum_type);

        if (enums.metadata.enum_array()[Enums::Indexing::offset(schema)] ||
            std::ranges::contains(helpers, LanguageKeyword::traits)) {
            emission.header_global = {
                namespace_node(store_text("ioj"), enum_traits(ctx, schema, enum_type))};
        }

        std::vector<EnumeratorId> dense;
        if (std::ranges::any_of(helpers, is_schema_enum_helper_string_conversion)) {
            auto const values{enums.values[schema]};
            auto const count{values.size()};
            auto const& codes{ctx.semantic.enumerators.code};
            if (std::ranges::all_of(values, [&](EnumeratorId id) {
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
                auto const category{helper == lispb::LanguageKeyword::to_string ? "Name"
                                    : helper == lispb::LanguageKeyword::to_display_string
                                        ? "Display"
                                        : "Serialized"};
                auto packed_enum_strings_result{packed_enum_strings(ctx, schema, category, dense)};
                RETURN_IF_ERROR(packed_enum_strings_result);
                emission.header_global.push_back(*packed_enum_strings_result);
            }
        }

        if (std::ranges::contains(helpers, LanguageKeyword::formatter)) {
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
                             std::span<EnumeratorId const> dense) -> ErrorOr<NodeId> {

        auto const& enums{ctx.graph.enums};
        auto const& enumerators{ctx.semantic.enumerators};
        auto const values{dense.empty() ? enums.values[schema] : dense};

        auto const qualified{ctx.spelling(schema)};
        auto const enum_type{named_type(qualified, NameOrigin::global)};

        std::vector<Syntax> sparse_keys;

        if (dense.empty()) {
            for (auto value : values) {
                sparse_keys.push_back(scope_member(enum_type, enumerators.name[value]));
            }
        }

        auto const name{ctx.text(ctx.graph.name(schema))};
        std::vector<std::string> names;
        names.reserve(values.size());

        for (auto const value : values) {
            auto const value_name{ctx.text(enumerators.name[value])};
            names.push_back(
                category == "Serialized" ? ctx.optional_text(enumerators.serialized_name[value])
                                               .value_or(std::format("<invalid {}>", name))
                : category == "Display"
                    ? ctx.optional_text(enumerators.display_name[value]).value_or(value_name)
                    : value_name);
        }

        return enum_strings_specialization(
            ctx.diagnostics, qualified, category, names, sparse_keys);
    }

    auto enum_values(LoweringContext& ctx, TypeId schema) -> std::vector<EnumValueId> {
        auto const& enumerators{ctx.semantic.enumerators};
        auto const members{ctx.graph.enums.values[schema]};
        std::vector<EnumValueId> values;
        values.reserve(members.size());

        for (auto const value : members) {
            auto const code{enumerators.code[value]};
            auto const initializer{code.negative ? literal(*packed_integer_as_signed(code))
                                                 : literal(code.magnitude)};
            values.push_back(enumerator(enumerators.name[value], initializer));
        }

        return values;
    }

    auto enum_underlying_type(LoweringContext& ctx, TypeId schema) -> CppTypeId {
        auto const& metadata{ctx.graph.enums.metadata};
        auto const row{Enums::Indexing::offset(schema)};
        return std_types().integer(metadata.width()[row], metadata.minimum_value()[row].negative);
    }

    auto enum_bit_width_comment(LoweringContext& ctx, TypeId const schema) -> NodeId {
        auto const width{ctx.graph.enums.metadata.width()[Enums::Indexing::offset(schema)]};
        return line_comment(std::format("Logical bit width: {}.", width));
    }

    auto enum_range_declaration(LoweringContext& ctx,
                                TypeId const schema,
                                CppTypeId const enum_type) -> Nodes {
        auto const& metadata{ctx.graph.enums.metadata};
        auto const row{Enums::Indexing::offset(schema)};
        auto const first{metadata.first()[row]};
        auto const last{metadata.last()[row]};

        auto const range_type{template_type(
            named_type(
                "ioj::MinMax", NameOrigin::global, {dependency("ioj::MinMax", "ioj/min_max.h")}),
            {enum_type})};
        auto enumerator_value = [&](EnumeratorId const value) {
            return scope_member(enum_type, ctx.semantic.enumerators.name[value]);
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
        auto const& enumerators{ctx.semantic.enumerators};
        auto const& enums{ctx.graph.enums};
        auto const row{Enums::Indexing::offset(schema)};
        auto const chunk{enums.metadata.groups()[row]};
        auto const groups{enums.groups.view(chunk.offset, chunk.count).resolve()};

        auto result{node_list()};
        auto const unsigned_storage{!enums.metadata.minimum_value()[row].negative};

        auto code = [&](EnumeratorId id) { return enumerators.code[id]; };
        auto member = [&](EnumeratorId id) {
            return scope_member(enum_type, enumerators.name[id]);
        };

        auto const group_count{groups.num()};
        for (std::uint32_t g{}; g < group_count; ++g) {
            auto const group{groups.names()[g]};
            auto const ordered{groups.ordered()[g]};
            auto const distinct{groups.distinct()[g]};
            auto const values{
                std::span{enums.group_ordered_values}.subspan(ordered.offset, ordered.count)};
            auto const members{
                std::span{enums.group_distinct_values}.subspan(distinct.offset, distinct.count)};

            std::vector<Syntax> array_values;
            array_values.reserve(values.size());
            for (auto value : values) {
                array_values.push_back(member(value));
            }

            auto const array_name{std::format(
                "{}_{}_values", snake_case_type_name(ctx.text(enum_name), false), ctx.text(group))};
            auto const array_type{template_type(
                std_types().array, {type_reference(enum_type), literal(array_values.size())})};
            result.add(variable(array_type,
                                this->name(array_name),
                                init_list(array_values),
                                {.flags = VariableOptions::inline_constexpr}),
                       2);

            if (auto const range{groups.ranges()[g]}) {
                auto const range_type{template_type(
                    named_type("ioj::EnumeratorRange",
                               NameOrigin::global,
                               {dependency("ioj::EnumeratorRange", "ioj/enumerator_range.h")}),
                    {enum_type})};
                auto const range_name{std::format("{}_{}_range",
                                                  snake_case_type_name(ctx.text(enum_name), false),
                                                  ctx.text(group))};
                result.add(variable(range_type,
                                    this->name(range_name),
                                    init_list({member(range->min), member(range->max)}),
                                    {.flags = VariableOptions::inline_constexpr}),
                           2);
            }

            Nodes body;
            auto const predicates{enum_group_predicates(
                ctx.ir,
                named("value"),
                members,
                member,
                [&](auto left, auto right) { return consecutive(code(left), code(right)); },
                [&](auto id) { return unsigned_storage && code(id).magnitude == 0; })};

            if (predicates.size() > 4) {
                std::vector<SwitchCaseId> cases;

                for (auto const id : members) {
                    auto const body_block{id == members.back() ? block({return_stmt(literal(true))})
                                                               : block({})};
                    cases.push_back(switch_case(member(id), body_block, false));
                }

                cases.push_back(
                    switch_case(std::nullopt, block({return_stmt(literal(false))}), false));
                body = {switch_stmt(named("value"), cases)};
            } else {
                auto predicate{predicates.front()};
                auto const count{predicates.size()};

                for (std::size_t index{1}; index < count; ++index) {
                    predicate = binary(BinaryOperator::logical_or, predicate, predicates[index]);
                }

                body.push_back(return_stmt(predicate));
            }

            result.add(
                header_function(add_function(
                    {.name = this->name("is_" + ctx.text(group)),
                     .return_type = std_types().bool_,
                     .return_syntax = ReturnSyntax::trailing,
                     .parameters = {parameter(decorate_type(enum_type, "", " const"), "value")},
                     .implementation = {.kind = FunctionImplementationKind::body, .body = body},
                     .exception_specification = {.kind = FunctionExceptionKind::noexcept_},
                     .flags = FunctionDefinition::nodiscard_constexpr_header_definition})),
                2);
        }

        return result.build();
    }

    auto enum_declaration(LoweringContext& ctx, TypeId const schema) -> Nodes {
        auto const& enums{ctx.graph.enums};
        auto const alias{ctx.text(ctx.graph.name(schema)) + "Underlying"};
        auto decls{node_list()};
        decls.add(using_declaration(store_text(alias), enum_underlying_type(ctx, schema)), 2);
        decls.add(enum_bit_width_comment(ctx, schema), 1);

        if (auto const description{enums.metadata.description()[Enums::Indexing::offset(schema)]}) {
            decls.add(line_comment(ctx.text(*description)), 1);
        }

        decls.add(enumeration(ctx.graph.name(schema), intern_type(alias), enum_values(ctx, schema)),
                  2);
        auto const helpers{enums.helpers[schema]};

        for (auto const helper : language_keyword_schema_enum_helper_string_conversion_values) {
            if (std::ranges::contains(helpers, helper)) {
                auto const name{helper == lispb::LanguageKeyword::to_string ? "to_string"
                                : helper == lispb::LanguageKeyword::to_display_string
                                    ? "to_display_string"
                                    : "to_serialized_string"};
                decls.add(using_import(
                              named_type(std::format("ioj::{}", name),
                                         {dependency("ioj::enum_strings", "ioj/enum_strings.h")})),
                          1);
            }
        }

        return decls.build();
    }

    auto enum_parser(LoweringContext& ctx, TypeId const schema) -> Nodes {
        auto const& enums{ctx.graph.enums};
        auto const& enumerators{ctx.semantic.enumerators};
        auto const name{ctx.text(ctx.graph.name(schema))};
        auto const snake_name{snake_case_type_name(name)};
        auto const helpers{enums.helpers[schema]};

        auto parsers{node_list()};
        if (!std::ranges::contains(helpers, LanguageKeyword::try_parse_serialized)) {
            return {};
        }

        std::vector<StringEnumEntry> entries;
        bool indexed{true};

        for (auto const value : enums.values[schema]) {
            auto const code{enumerators.code[value]};
            auto const value_name{ctx.text(enumerators.name[value])};
            auto const serialized{enumerators.serialized_name[value]};
            if (!serialized) {
                continue;
            }

            std::string key{ctx.text(*serialized)};
            indexed = indexed && code == SignedMagnitude{entries.size()};
            entries.push_back({std::move(key), scope_member(named_type(name), value_name)});
        }

        parsers.add(lower_string_enum_parser(
                        ctx, "try_parse_serialized_" + snake_name, name, "value", entries, indexed),
                    2);
        return parsers.build();
    }

    auto enum_cycle(LoweringContext& ctx,
                    TypeId const schema,
                    CppTypeId const enum_type,
                    lispb::LanguageKeyword helper) -> NodeId {
        auto const values{ctx.graph.enums.non_count_values(schema)};
        auto const& names{ctx.semantic.enumerators.name};
        std::vector<SwitchCaseId> cases;
        auto const count{values.size()};
        auto const step{helper == lispb::LanguageKeyword::cycle_next ? 1u : count - 1};

        for (std::size_t index{}; index < count; ++index) {
            cases.push_back(switch_case(scope_member(enum_type, names[values[index]]),
                                        block({return_stmt(scope_member(
                                            enum_type, names[values[(index + step) % count]]))})));
        }

        cases.push_back(switch_case(
            std::nullopt, block({assertion(literal(false)), return_stmt(named("value"))})));
        FunctionDefinition const function{
            .name = name(helper == lispb::LanguageKeyword::cycle_next ? "cycle_next"
                                                                      : "cycle_previous"),
            .return_type = enum_type,
            .return_syntax = ReturnSyntax::trailing,
            .parameters = {parameter(decorate_type(enum_type, "", " const"), "value")},
            .implementation = {.kind = FunctionImplementationKind::body,
                               .body = {switch_stmt(named("value"), cases)}},
            .exception_specification = {.kind = FunctionExceptionKind::noexcept_},
            .flags = FunctionDefinition::nodiscard_constexpr_header_definition};
        return header_function(add_function(function));
    }

    auto enum_traits(LoweringContext& ctx, TypeId schema, CppTypeId const enum_type) -> Nodes {
        auto const& enums{ctx.graph.enums};
        auto const members{enums.non_count_values(schema)};
        auto result{node_list()};

        if (std::ranges::contains(enums.helpers[schema], lispb::LanguageKeyword::traits)) {
            std::vector<Syntax> values;
            values.reserve(members.size());

            for (auto const value : members) {
                values.push_back(scope_member(enum_type, ctx.semantic.enumerators.name[value]));
            }

            auto const traits{add_record(
                {.name = template_id(this->name("EnumTraits"), {type_reference(enum_type)}),
                 .children = {constexpr_member(
                     std_types().array, store_text("values"), init_list(values))},
                 .template_declaration = template_specialization()})};
            result.add(traits, 2);
        }

        if (enums.metadata.enum_array()[Enums::Indexing::offset(schema)]) {
            result.add(enum_count_specialization(enum_type, members.size()));
        }

        return result.build();
    }

    auto enum_formatter(LoweringContext& ctx, TypeId schema) -> NodeId {
        auto const enum_type{named_type("::" + ctx.spelling(schema), NameOrigin::global)};
        auto const formatter{
            add_record({.name = template_id(this->name("formatter"), {type_reference(enum_type)}),
                        .children = {},
                        .bases = {template_type(
                            named_type("ioj::EnumFormatter",
                                       NameOrigin::global,
                                       {dependency("ioj::EnumFormatter", "ioj/enum_formatter.h")}),
                            {enum_type})},
                        .template_declaration = template_specialization()})};
        return namespace_node(store_text("std"), {formatter});
    }
};

} // namespace

auto enum_count_specialization(LoweringContext& ctx, CppTypeId enum_type, std::size_t const count)
    -> NodeId {
    return EnumLowering{ctx.ir}.enum_count_specialization(enum_type, count);
}

auto enum_strings_specialization(LoweringContext& ctx,
                                 std::string_view qualified,
                                 std::string_view category,
                                 std::span<std::string const> names) -> ErrorOr<NodeId> {
    return EnumLowering{ctx.ir}.enum_strings_specialization(
        ctx.diagnostics, qualified, category, names);
}

auto lower_enum(LoweringContext& ctx, TypeId schema) -> ErrorOr<DeclarationEmission> {
    return EnumLowering{ctx.ir}.lower_enum(ctx, schema);
}

} // namespace lispb::cpp::detail
