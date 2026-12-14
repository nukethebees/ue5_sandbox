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
#include <lispb/fixed_width_integer_types.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/enum_signedness.h>
#include <lispb/schema/enum_storage_requirement.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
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

    auto enum_strings_specialization(std::string_view qualified,
                                     std::string_view category,
                                     std::span<std::string const> names,
                                     std::span<Syntax const> sparse_keys = {}) -> NodeId {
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
            throw std::length_error{"Enum string table exceeds uint32_t offsets"};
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
        return namespace_node(store_text("ioj"), {variable_id});
    }

    auto lower_enum(LoweringContext& ctx, DeclarationHandle schema, ModuleSettingsId settings)
        -> DeclarationEmission {
        auto const& enums{ctx.declarations.enums};
        DeclarationEmission emission;
        if (!enums.cpp_projection[schema]) {
            return emission;
        }

        auto const qualified{qualified_enum_name(ctx, settings, schema)};
        auto const enum_type{named_type(qualified.contains("::") ? qualified : "::" + qualified,
                                        NameOrigin::global)};
        if (enums.native_api[schema]) {
            auto prefix{node_list()};
            auto const needs_traits{
                std::ranges::contains(ctx.declarations.items(enums.helpers[schema]),
                                      lispb::LanguageKeyword::traits) ||
                enums.enum_array[schema]};
            prefix.add(include(store_text("ioj/enum_traits.h"), IncludeStyle::quoted), 2);
            emission.header_prefix = prefix.build();
            auto decls{node_list()};
            decls.append({native_enum_declaration(ctx, schema), native_enum_parsers(ctx, schema)});
            for (auto helper : ctx.declarations.items(enums.helpers[schema])) {
                if (helper == lispb::LanguageKeyword::cycle_next ||
                    helper == lispb::LanguageKeyword::cycle_previous) {
                    decls.add(native_enum_cycle(ctx, schema, enum_type, helper), 2);
                }
            }

            decls.append(group_declarations(ctx, schema, enum_type, enums.name[schema]));
            emission.header = decls.build();
            emission.header_immediate_global = enum_range_declaration(ctx, schema, enum_type);
            if (needs_traits) {
                emission.header_global = {
                    namespace_node(store_text("ioj"), native_enum_traits(ctx, schema, enum_type))};
            }

            auto const helpers{ctx.declarations.items(enums.helpers[schema])};
            for (auto const helper : language_keyword_schema_enum_helper_string_conversion_values) {
                if (std::ranges::contains(helpers, helper)) {
                    auto const category{helper == lispb::LanguageKeyword::to_string ? "Name"
                                        : helper == lispb::LanguageKeyword::to_display_string
                                            ? "Display"
                                            : "Serialized"};
                    emission.header_global.push_back(
                        packed_enum_strings(ctx, settings, schema, category));
                }
            }

            if (std::ranges::contains(ctx.declarations.items(enums.helpers[schema]),
                                      lispb::LanguageKeyword::formatter)) {
                emission.header_global.push_back(native_enum_formatter(ctx, settings, schema));
            }

            return emission;
        }

        auto decls{node_list()};
        auto const underlying{enum_underlying_type(ctx, schema)};
        auto const underlying_alias{ctx.text(enums.name[schema]) + "Underlying"};
        decls.add(using_declaration(store_text(underlying_alias), underlying), 2);

        decls.add(enum_bit_width_comment(ctx, schema), 1);
        if (auto const description{ctx.declarations.enums.description[schema]}) {
            decls.add(line_comment(ctx.text(*description)), 1);
        }

        decls.add(enumeration(
                      enums.name[schema], intern_type(underlying_alias), enum_values(ctx, schema)),
                  2);

        emission.header_immediate_global = enum_range_declaration(ctx, schema, enum_type);
        emission.header_prefix.push_back(
            include(store_text("ioj/enum_traits.h"), IncludeStyle::quoted));
        if (enums.enum_array[schema]) {
            emission.header_global.push_back(namespace_node(
                store_text("ioj"),
                {enum_count_specialization(enum_type, enums.values[schema].size())}));
        }

        decls.append(group_declarations(ctx, schema, enum_type, enums.name[schema]));
        emission.header = decls.build();

        return emission;
    }

  private:
    /* **************************************** */
    // Construction helpers
    /* **************************************** */
    auto qualified_enum_name(LoweringContext& ctx,
                             ModuleSettingsId settings,
                             DeclarationHandle schema) -> std::string {
        auto const& settings_store{ctx.declarations.module_settings_store};
        auto const namespace_name{settings_store.namespace_name[settings]};
        auto const& enums{ctx.declarations.enums};
        auto name{ctx.text(enums.name[schema])};
        if (namespace_name) {
            return std::format("{}::{}", ctx.text(*namespace_name), name);
        }

        return name;
    }

    auto packed_enum_strings(LoweringContext& ctx,
                             ModuleSettingsId settings,
                             DeclarationHandle schema,
                             std::string_view category) -> NodeId {
        auto const& enums{ctx.declarations.enums};
        auto const& enumerators{ctx.declarations.enumerators};
        auto const& domains{ctx.semantic.enum_domains()};
        auto const domain{domains.find(schema)};
        auto const declared_values{ctx.declarations.items(enums.values[schema])};
        auto const value_count{declared_values.size()};
        auto const qualified{qualified_enum_name(ctx, settings, schema)};
        auto const enum_type{named_type(qualified, NameOrigin::global)};
        auto const dense{!domains.minimum_value[domain]->negative &&
                         domains.maximum_value[domain]->magnitude < value_count};
        std::vector<EnumeratorId> values(value_count);
        std::vector<Syntax> sparse_keys;
        for (std::size_t ordinal{}; ordinal < value_count; ++ordinal) {
            auto const value{declared_values[ordinal]};
            if (dense) {
                values[domains.code(domain, ordinal)->magnitude] = value;
            } else {
                values[ordinal] = value;
                sparse_keys.push_back(scope_member(enum_type, enumerators.name[value]));
            }
        }

        auto const name{ctx.text(enums.name[schema])};
        std::vector<std::string> names;
        names.reserve(value_count);
        for (auto const value : values) {
            auto const value_name{ctx.text(enumerators.name[value])};
            names.push_back(
                category == "Serialized" ? ctx.optional_text(enumerators.serialized_name[value])
                                               .value_or(std::format("<invalid {}>", name))
                : category == "Display"
                    ? ctx.optional_text(enumerators.display_name[value]).value_or(value_name)
                    : value_name);
        }

        return enum_strings_specialization(qualified, category, names, sparse_keys);
    }

    auto enum_values(LoweringContext& ctx, DeclarationHandle schema) -> std::vector<EnumValueId> {
        auto const& decls{ctx.declarations};
        auto const& enumerators{decls.enumerators};
        std::vector<EnumValueId> values;
        values.reserve(decls.enums.values[schema].size());
        for (auto const value : decls.items(decls.enums.values[schema])) {
            std::optional<Syntax> initializer;
            if (auto const code{enumerators.initializer[value]}) {
                initializer = code->negative ? literal(*packed_integer_as_signed(*code))
                                             : literal(code->magnitude);
            }
            values.push_back(enumerator(enumerators.name[value], initializer));
        }

        return values;
    }

    auto native_enum_name(LoweringContext& ctx, ModuleSettingsId settings, DeclarationHandle schema)
        -> std::string {
        return "::" + qualified_enum_name(ctx, settings, schema);
    }

    auto enum_underlying_type(LoweringContext& ctx, DeclarationHandle schema) -> CppTypeId {
        auto const& enums{ctx.declarations.enums};
        if (auto const& projection{enums.cpp_projection[schema]};
            projection && projection->storage.value != 0) {
            return ctx.resolve(projection->storage);
        }

        if (enums.underlying_type[schema].has_value()) {
            return ctx.resolve(*enums.underlying_type[schema]);
        }

        auto const& domains{ctx.semantic.enum_domains()};
        auto const domain{domains.find(schema)};
        auto const requirement{
            schema::derive_enum_storage_requirement(domains, domain, enums.bit_width[schema])};
        if (!requirement.has_value()) {
            throw std::invalid_argument{std::format(
                "Enum '{}' has no derivable C++ backing storage", ctx.text(enums.name[schema]))};
        }

        return std_types().integer(requirement->bit_width,
                                   requirement->signedness == schema::EnumSignedness::signed_);
    }

    auto enum_bit_width_comment(LoweringContext& ctx, DeclarationHandle const schema) -> NodeId {
        auto const& enums{ctx.declarations.enums};
        auto const& domains{ctx.semantic.enum_domains()};
        auto const width{enums.bit_width[schema].has_value()
                             ? std::optional<std::uint8_t>{*enums.bit_width[schema]}
                             : domains.minimum_required_bits[domains.index(domains.find(schema))]};
        return line_comment(width ? std::format("Logical bit width: {}.", *width)
                                  : "Logical bit width depends on the enumerator expressions.");
    }

    auto enum_range_declaration(LoweringContext& ctx,
                                DeclarationHandle const schema,
                                CppTypeId const enum_type) -> Nodes {
        auto const& domains{ctx.semantic.enum_domains()};
        auto const domain{domains.find(schema)};
        auto const values{domains.values(domain)};
        auto const count{values.size()};
        std::optional<PackedIntegerValue> minimum;
        std::optional<PackedIntegerValue> maximum;
        EnumeratorId first{};
        EnumeratorId last{};
        for (std::size_t ordinal{}; ordinal < count; ++ordinal) {
            auto const value{values[ordinal]};
            if (value == domains.count_value[domain]) {
                continue;
            }

            auto const code{domains.code(domain, ordinal)};
            if (!code) {
                return {};
            }

            auto const number{*code};
            if (!minimum || number < *minimum) {
                minimum = number;
                first = value;
            }

            if (!maximum || *maximum < number) {
                maximum = number;
                last = value;
            }
        }

        if (!minimum) {
            return {};
        }

        auto const range_type{template_type(
            named_type(
                "ioj::MinMax", NameOrigin::global, {dependency("ioj::MinMax", "ioj/min_max.h")}),
            {enum_type})};
        auto enumerator_value = [&](EnumeratorId const value) {
            return scope_member(enum_type, ctx.declarations.enumerators.name[value]);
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
                            DeclarationHandle const schema,
                            CppTypeId const enum_type,
                            StringId const enum_name) -> Nodes {
        auto const& declarations{ctx.declarations};
        auto const& enumerators{declarations.enumerators};
        auto const& domains{ctx.semantic.enum_domains()};
        auto const domain{domains.find(schema)};
        auto const values{domains.values(domain)};
        std::vector<StringId> groups;
        for (auto const value : values) {
            for (auto const group : declarations.items(enumerators.groups[value])) {
                if (!std::ranges::contains(groups, group)) {
                    groups.push_back(group);
                }
            }
        }

        auto result{node_list()};
        if (groups.empty()) {
            return result.build();
        }

        auto const underlying{type_spelling(enum_underlying_type(ctx, schema))};
        auto const unsigned_storage{
            std::ranges::any_of(fixed_width_integer_types, [&](auto const& entry) {
                return !entry.type.is_signed() &&
                       (underlying == entry.name || underlying == entry.native_name);
            })};
        auto code = [&](std::size_t const ordinal) { return *domains.code(domain, ordinal); };
        auto member = [&](std::size_t const ordinal) {
            return scope_member(enum_type, enumerators.name[values[ordinal]]);
        };
        auto consecutive = [](PackedIntegerValue const left, PackedIntegerValue const right) {
            if (left.negative) {
                return left.magnitude == 1
                         ? right.magnitude == 0
                         : right.negative && right.magnitude == left.magnitude - 1;
            }

            return !right.negative &&
                   left.magnitude != (std::numeric_limits<std::uint64_t>::max)() &&
                   right.magnitude == left.magnitude + 1;
        };

        for (auto const group : groups) {
            std::vector<std::size_t> members;
            std::vector<Syntax> array_values;
            bool known{true};
            auto const count{values.size()};
            auto const count_name{declarations.enums.count[schema]};
            for (std::size_t ordinal{}; ordinal < count; ++ordinal) {
                if (std::ranges::contains(declarations.items(enumerators.groups[values[ordinal]]),
                                          group)) {
                    members.push_back(ordinal);
                    if (!count_name || enumerators.name[values[ordinal]] != *count_name) {
                        array_values.push_back(member(ordinal));
                    }
                    known = known && domains.code(domain, ordinal).has_value();
                }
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

            std::vector<Expr> predicates;
            if (std::ranges::contains(
                    declarations.items(declarations.enums.contiguous_groups[schema]), group)) {
                std::vector<std::size_t> range_members;
                for (auto const ordinal : members) {
                    if (!count_name || enumerators.name[values[ordinal]] != *count_name) {
                        range_members.push_back(ordinal);
                    }
                }

                std::stable_sort(range_members.begin(),
                                 range_members.end(),
                                 [&](auto left, auto right) { return code(left) < code(right); });
                auto const duplicates{
                    std::ranges::unique(range_members, [&](auto left, auto right) {
                        return code(left) == code(right);
                    })};
                range_members.erase(duplicates.begin(), duplicates.end());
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
                                    init_list({member(range_members.front()),
                                               member(range_members.back())}),
                                    {.flags = VariableOptions::inline_constexpr}),
                           2);
            }

            Nodes body;
            if (known) {
                std::ranges::sort(members,
                                  [&](auto left, auto right) { return code(left) < code(right); });
                auto const duplicates{std::ranges::unique(
                    members, [&](auto left, auto right) { return code(left) == code(right); })};
                members.erase(duplicates.begin(), duplicates.end());
                predicates = enum_group_predicates(
                    ctx.ir,
                    named("value"),
                    members,
                    member,
                    [&](auto left, auto right) { return consecutive(code(left), code(right)); },
                    [&](auto ordinal) { return unsigned_storage && code(ordinal).magnitude == 0; });
                if (predicates.size() > 4) {
                    std::vector<SwitchCaseId> cases;
                    for (auto const ordinal : members) {
                        auto const body_block{ordinal == members.back()
                                                  ? block({return_stmt(literal(true))})
                                                  : block({})};
                        cases.push_back(switch_case(member(ordinal), body_block, false));
                    }

                    cases.push_back(
                        switch_case(std::nullopt, block({return_stmt(literal(false))}), false));
                    body = {switch_stmt(named("value"), cases)};
                }
            } else {
                for (auto const ordinal : members) {
                    predicates.push_back(
                        binary(BinaryOperator::equal, named("value"), member(ordinal)));
                }
            }

            if (body.empty()) {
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

    auto native_enum_declaration(LoweringContext& ctx, DeclarationHandle const schema) -> Nodes {
        auto const& enums{ctx.declarations.enums};
        auto const alias{ctx.text(enums.name[schema]) + "Underlying"};
        auto decls{node_list()};
        decls.add(using_declaration(store_text(alias), enum_underlying_type(ctx, schema)), 2);
        decls.add(enum_bit_width_comment(ctx, schema), 1);
        if (auto const description{ctx.declarations.enums.description[schema]}) {
            decls.add(line_comment(ctx.text(*description)), 1);
        }

        decls.add(enumeration(enums.name[schema], intern_type(alias), enum_values(ctx, schema)), 2);
        auto const helpers{ctx.declarations.items(enums.helpers[schema])};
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

    auto native_enum_parsers(LoweringContext& ctx, DeclarationHandle const schema) -> Nodes {
        auto const& enums{ctx.declarations.enums};
        auto const& enumerators{ctx.declarations.enumerators};
        auto const name{ctx.text(enums.name[schema])};
        auto const snake_name{snake_case_type_name(name)};
        auto const helpers{ctx.declarations.items(enums.helpers[schema])};
        auto const& domains{ctx.semantic.enum_domains()};
        auto const domain{domains.find(schema)};
        auto parsers{node_list()};
        for (auto const helper : language_keyword_schema_enum_helper_parser_values) {
            if (!std::ranges::contains(helpers, helper)) {
                continue;
            }

            std::vector<StringEnumEntry> entries;
            bool indexed{true};
            std::size_t ordinal{};
            for (auto const value : ctx.declarations.items(enums.values[schema])) {
                auto const code{domains.code(domain, ordinal++)};
                auto const value_name{ctx.text(enumerators.name[value])};
                std::string key;
                if (helper == lispb::LanguageKeyword::try_parse_serialized) {
                    auto const serialized{enumerators.serialized_name[value]};
                    if (!serialized) {
                        continue;
                    }
                    key = ctx.text(*serialized);
                } else {
                    key = value_name;
                }
                indexed = indexed && code && !code->negative && code->magnitude == entries.size();
                entries.push_back({std::move(key), scope_member(named_type(name), value_name)});
            }

            auto const prefix{helper == lispb::LanguageKeyword::try_parse
                                  ? "try_parse_"
                                  : "try_parse_serialized_"};
            parsers.add(
                lower_string_enum_parser(ctx, prefix + snake_name, name, "value", entries, indexed),
                2);
        }

        return parsers.build();
    }

    auto native_enum_cycle(LoweringContext& ctx,
                           DeclarationHandle const schema,
                           CppTypeId const enum_type,
                           lispb::LanguageKeyword helper) -> NodeId {
        auto const& enums{ctx.declarations.enums};
        std::vector<StringId> values;
        for (auto const value : ctx.declarations.items(enums.values[schema])) {
            auto const name{ctx.declarations.enumerators.name[value]};
            if (!enums.count[schema] || name != *enums.count[schema]) {
                values.push_back(name);
            }
        }

        std::vector<SwitchCaseId> cases;
        auto const count{values.size()};
        auto const step{helper == lispb::LanguageKeyword::cycle_next ? 1u : count - 1};
        for (std::size_t index{}; index < count; ++index) {
            cases.push_back(switch_case(
                scope_member(enum_type, values[index]),
                block({return_stmt(scope_member(enum_type, values[(index + step) % count]))})));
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

    auto native_enum_traits(LoweringContext& ctx,
                            DeclarationHandle schema,
                            CppTypeId const enum_type) -> Nodes {
        auto const& enums{ctx.declarations.enums};
        auto const value_count{enums.values[schema].size() - (enums.count[schema] ? 1 : 0)};
        auto result{node_list()};
        if (std::ranges::contains(ctx.declarations.items(enums.helpers[schema]),
                                  lispb::LanguageKeyword::traits)) {
            std::vector<Syntax> values;
            values.reserve(value_count);
            for (auto const value : ctx.declarations.items(enums.values[schema])) {
                auto const name{ctx.declarations.enumerators.name[value]};
                if (enums.count[schema] && name == *enums.count[schema]) {
                    continue;
                }

                values.push_back(scope_member(enum_type, name));
            }

            auto const traits{add_record(
                {.name = template_id(this->name("EnumTraits"), {type_reference(enum_type)}),
                 .children = {constexpr_member(
                     std_types().array, store_text("values"), init_list(values))},
                 .template_declaration = template_specialization()})};
            result.add(traits, 2);
        }

        if (enums.enum_array[schema]) {
            result.add(enum_count_specialization(enum_type, value_count));
        }

        return result.build();
    }

    auto native_enum_formatter(LoweringContext& ctx,
                               ModuleSettingsId settings,
                               DeclarationHandle schema) -> NodeId {
        auto const enum_type{
            named_type(native_enum_name(ctx, settings, schema), NameOrigin::global)};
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
                                 std::span<std::string const> names) -> NodeId {
    return EnumLowering{ctx.ir}.enum_strings_specialization(qualified, category, names);
}
auto lower_enum(LoweringContext& ctx, DeclarationHandle schema, ModuleSettingsId settings)
    -> DeclarationEmission {
    return EnumLowering{ctx.ir}.lower_enum(ctx, schema, settings);
}

} // namespace lispb::cpp::detail
