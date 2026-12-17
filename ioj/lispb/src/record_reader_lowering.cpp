#include "record_reader_lowering.h"

#include "declaration_emission.h"
#include "enum_group_predicates.h"
#include "lowering_context.h"
#include "lowering_utils.h"
#include <ioj/ascii.h>
#include <ioj/expected.h>

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/diagnostics.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/s7_field_options.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
auto record_reader_header_path(std::string_view const header) -> std::string {
    auto const path{std::filesystem::path{header}};
    return (path.parent_path() /
            std::format("{}_reader{}", path.stem().string(), path.extension().string()))
        .generic_string();
}

namespace {

auto allows_none(LoweringContext const& ctx, schema::RecordArgument const& field) -> bool {
    return field.default_value.kind == InitializerKind::target &&
           ctx.text(ctx.declarations.initializers.texts[field.default_value.index]) == ":none";
}

auto requires_construction(LoweringContext const& ctx,
                           schema::RecordArgument const& field,
                           bool packed) -> bool {
    return !packed && !field.storage.value &&
           ctx.declarations.child_occurrences.initializer[field.member].kind ==
               InitializerKind::absent;
}

auto has_checks(S7FieldOptions const& rule) -> bool {
    return rule.flags.nonzero() || rule.flags.positive() || rule.flags.nonnegative() ||
           rule.flags.finite() || rule.flags.nonempty() || rule.minimum.kind != BoundKind::absent ||
           rule.maximum.kind != BoundKind::absent;
}

auto module_has_reader(LoweringContext const& ctx, ModuleHandle module) -> bool {
    auto const& records{ctx.declarations.records};
    for (auto const record : ctx.declarations.expanded_declarations(module)) {
        if (record.kind() != LanguageKeyword::record || !records.s7_projection[record]) {
            continue;
        }

        auto const type{ctx.semantic.find_declared(module, records.name[record]).value()};
        auto const& fields{
            ctx.semantic.definitions().records.arguments[ctx.semantic.definition(type)]};
        auto const packed{records.packed[record]};
        for (auto const& field : fields) {
            if (field.kind != schema::ArgumentKind::excluded &&
                (allows_none(ctx, field) || requires_construction(ctx, field, packed) ||
                 has_checks(ctx.declarations.child_occurrences.s7[field.member]))) {
                return true;
            }
        }
    }
    return false;
}

class RecordReaderLowering : public CppIRBuilder {
  public:
    explicit RecordReaderLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto lower(LoweringContext& ctx, DeclarationHandle const record, DeclarationEmission& emission)
        -> DiagnosticId {
        auto const& records{ctx.declarations.records};
        auto const type{ctx.semantic.find_declared(ctx.module, records.name[record]).value()};
        auto const value_type{named_type(ctx.text(ctx.semantic.cpp_spelling(type)) +
                                             (records.constraint_policy[record] ? "Value" : ""),
                                         NameOrigin::global)};
        auto const packed{records.packed[record]};
        auto const& fields{
            ctx.semantic.definitions().records.arguments[ctx.semantic.definition(type)]};
        auto const projected{packed || std::ranges::any_of(fields, [](auto field) {
                                 return field.storage.value != 0;
                             })};
        auto const& s7{*records.s7_projection[record]};
        auto const positional{s7.positional != 0};
        auto schema{node_list()};
        schema.add(
            constexpr_member(std_types().string_view, store_text("tag"), string_literal(s7.tag)));

        std::vector<std::string> keys;
        std::vector<Syntax> names;
        std::vector<Syntax> absent;
        bool needs_construction{};
        for (auto const& path : fields) {
            auto const field{path.member};
            if (path.kind == schema::ArgumentKind::excluded) {
                names.push_back(string_literal(""));
                continue;
            }

            auto const key{schema::scheme_field_name(ctx.semantic, field)};
            if (key.empty() || !std::ranges::all_of(key, ioj::is_lowercase_symbol_character)) {
                return ctx.diagnostics
                    .add<DiagnosticKind::
                             s7_field_names_must_contain_lowercase_letters_digits_or_hyphens>({});
            }
            keys.push_back(key);
            if (allows_none(ctx, path)) {
                absent.push_back(literal(names.size()));
            }
            names.push_back(string_literal(key));
            needs_construction = needs_construction || requires_construction(ctx, path, packed);
        }

        std::ranges::sort(keys);
        if (auto const duplicate{std::ranges::adjacent_find(keys)}; duplicate != keys.end()) {
            return ctx.diagnostics.add<DiagnosticKind::duplicate_s7_field_name>({}, *duplicate);
        }

        schema.add(array_member("field_names", std_types().string_view, names));
        if (positional) {
            schema.add(
                constexpr_member(std_types().bool_, store_text("positional"), literal(true)));
        }

        std::vector<CppTypeId> bases;
        if (projected) {
            bases.push_back(projection(ctx, value_type, fields, packed));
        }
        auto const metadata{add_record({
            .name = template_id(name("RecordSchema"), {type_reference(value_type)}),
            .children = schema.build(),
            .bases = bases,
            .template_declaration = template_specialization(),
            .dependencies = {dependency("ioj::s7::RecordSchema", "ioj/s7/record_schema.h")},
        })};

        collect_reader_includes(ctx, type, emission.reader_includes);

        auto declarations{node_list()};
        if (!absent.empty()) {
            declarations.add(array_member("allows_none", std_types().size_t, absent), 2);
        }
        if (auto const checks{field_checks(ctx, fields)}) {
            emission.reader_includes.push_back(store_text("ioj/s7/field_constraints.h"));
            declarations.add(*checks, 2);
        }
        if (needs_construction) {
            declarations.add(construction(ctx, fields), 2);
        }

        auto children{declarations.build()};
        auto const s7_namespace{store_text("ioj::s7")};
        if (children.empty()) {
            emission.header_global.push_back(namespace_node(s7_namespace, {metadata}));
            return {};
        }

        auto const reader_name{template_id(name("TypeReader"), {type_reference(value_type)})};
        auto const forward{
            forward_declaration(reader_name, LanguageKeyword::struct_, template_specialization())};
        emission.header_global.push_back(namespace_node(s7_namespace, {metadata, forward}));

        auto const reader{add_record({
            .name = reader_name,
            .children = std::move(children),
            .bases = {template_type(named_type("ioj::s7::RecordReader", NameOrigin::global),
                                    {value_type})},
            .template_declaration = template_specialization(),
        })};
        ctx.ir.set_scope_bindings(reader, std::array{store_text("value_type"), store_text("read")});
        emission.reader_declarations.push_back(reader);
        return {};
    }
  private:
    void collect_reader_includes(LoweringContext const& ctx,
                                 schema::TypeId root,
                                 std::vector<StringId>& includes) {
        auto const& records{ctx.declarations.records};
        std::vector<schema::TypeId> pending{root};
        for (std::size_t index{}; index < pending.size(); ++index) {
            auto const type{pending[index]};
            auto const module{ctx.semantic.module(type)};
            if (module != ctx.module && module_has_reader(ctx, module)) {
                auto const header{source_include(ctx, ctx.declarations.module_settings(module))};
                includes.push_back(store_text(record_reader_header_path(header)));
                continue;
            }

            auto const& projection{*records.s7_projection[ctx.semantic.source_declaration(type)]};
            auto const custom{ctx.declarations.items(projection.reader_includes)};
            includes.insert(includes.end(), custom.begin(), custom.end());
            for (auto const dependency : ctx.semantic.dependencies_of(type)) {
                auto const record{ctx.semantic.source_declaration(dependency)};
                if (record.value != 0 && record.kind() == LanguageKeyword::record &&
                    ctx.semantic.module(dependency) != ctx.module &&
                    records.s7_projection[record] &&
                    std::ranges::find(pending, dependency) == pending.end()) {
                    pending.push_back(dependency);
                }
            }
        }
    }

    auto projection(LoweringContext& ctx,
                    CppTypeId value_type,
                    std::span<schema::RecordArgument const> fields,
                    bool packed) -> CppTypeId {
        auto const& members{ctx.declarations.child_occurrences};
        auto const descriptor{[&](std::string_view type) {
            auto const symbol{"ioj::s7::" + std::string{type}};
            return named_type(
                symbol, NameOrigin::global, {dependency(symbol, "ioj/s7/record_projection.h")});
        }};
        std::vector<CppTypeId> descriptors;
        for (auto const& path : fields) {
            auto const member{path.member};
            auto const storage{path.storage};
            auto const field{members.name[member]};
            if (!packed && !storage.value) {
                descriptors.push_back(template_type(descriptor("DirectField"),
                                                    {address_of(scope_member(value_type, field))}));
                continue;
            }
            auto const owner{storage.value ? ctx.resolve(members.type[storage]) : value_type};
            std::vector<Syntax> access{
                address_of(scope_member(owner, field)),
                address_of(scope_member(owner, "set_" + ctx.text(field))),
            };
            if (storage.value) {
                access.push_back(address_of(scope_member(value_type, members.name[storage])));
            }
            descriptors.push_back(template_type(descriptor("PackedFieldAccess"), access));
        }
        return template_type(descriptor("RecordProjection"), descriptors);
    }

    /* **************************************** */
    // Construction helpers
    /* **************************************** */
    auto bound_literal(S7Bound const bound) -> Expr {
        if (bound.kind == BoundKind::float64) {
            return literal(bound.float64);
        }
        if (bound.integer.negative) {
            return literal(*packed_integer_as_signed(bound.integer));
        }
        return literal(bound.integer.magnitude);
    }
    auto constraint_arguments(LoweringContext& ctx, ChildOccurrenceId field)
        -> std::vector<Syntax> {
        auto const& members{ctx.declarations.child_occurrences};
        auto const& options{members.s7[members.index(field)]};
        std::vector<Syntax> checks;
        auto reference = [&](std::string_view name) {
            return type_reference(
                named_type("ioj::s7::constraints::" + std::string{name}, NameOrigin::global));
        };
        auto const constraint{[&](std::string_view check) { checks.push_back(reference(check)); }};
        if (options.flags.nonzero()) {
            constraint("nonzero");
        }
        if (options.flags.positive()) {
            constraint("positive");
        }
        if (options.flags.nonnegative()) {
            constraint("nonnegative");
        }
        if (options.flags.finite()) {
            constraint("finite");
        }
        if (options.flags.nonempty()) {
            constraint("nonempty");
        }
        if (options.minimum.kind != BoundKind::absent) {
            checks.push_back(call(reference("minimum"), {bound_literal(options.minimum)}));
        }
        if (options.maximum.kind != BoundKind::absent) {
            checks.push_back(call(reference("maximum"), {bound_literal(options.maximum)}));
        }
        return checks;
    }
    auto array_member(std::string_view name, CppTypeId type, std::span<Syntax const> values)
        -> NodeId {
        auto const array_type{
            template_type(std_types().array, {type, intern_type(std::to_string(values.size()))})};
        return constexpr_member(array_type, store_text(name), init_list(values));
    }
    auto field_checks(LoweringContext& ctx, std::span<schema::RecordArgument const> fields)
        -> std::optional<NodeId> {
        struct RuleGroup {
            S7FieldOptions options;
            std::vector<std::size_t> ordinals;
            std::vector<Syntax> checks;
        };
        std::vector<RuleGroup> groups;
        auto const& members{ctx.declarations.child_occurrences};
        auto const count{fields.size()};
        for (std::size_t index{}; index < count; ++index) {
            auto const field{fields[index].member};
            auto const& rule{members.s7[field]};
            if (fields[index].kind == schema::ArgumentKind::excluded || !has_checks(rule)) {
                continue;
            }

            auto const match{std::ranges::find_if(groups, [&](RuleGroup const& group) {
                auto const& other{group.options};
                return rule.minimum == other.minimum && rule.maximum == other.maximum &&
                       rule.flags.nonzero() == other.flags.nonzero() &&
                       rule.flags.positive() == other.flags.positive() &&
                       rule.flags.nonnegative() == other.flags.nonnegative() &&
                       rule.flags.finite() == other.flags.finite() &&
                       rule.flags.nonempty() == other.flags.nonempty();
            })};
            if (match != groups.end()) {
                match->ordinals.push_back(index);
            } else {
                groups.push_back({rule, {index}, constraint_arguments(ctx, field)});
            }
        }

        if (groups.empty()) {
            return {};
        }

        auto body{node_list()};
        for (auto const& group : groups) {
            auto const predicates{enum_group_predicates(
                ctx.ir,
                named("I"),
                group.ordinals,
                [&](std::size_t index) { return literal(index); },
                [](auto left, auto right) { return right == left + 1; },
                [](auto index) { return index == 0; })};
            auto condition{predicates.front()};
            for (auto const predicate : std::span{predicates}.subspan(1)) {
                condition = binary(BinaryOperator::logical_or, condition, predicate);
            }
            body.add(if_stmt(
                condition, block({expr_stmt(call(named("check"), group.checks))}), {}, true));
        }
        return header_function(add_function({
            .name = name("checks"),
            .return_type = std_types().void_,
            .parameters = {parameter("auto&&", "check")},
            .implementation = {.kind = FunctionImplementationKind::body, .body = body.build()},
            .receiver = FunctionReceiver::static_,
            .flags = FunctionDefinition::header_definition,
            .template_declaration = template_declaration(
                {value_template_parameter(std_types().size_t, store_text("I"))}),
        }));
    }
    auto construction(LoweringContext& ctx, std::span<schema::RecordArgument const> fields)
        -> NodeId {
        auto const& members{ctx.declarations.child_occurrences};
        std::vector<Syntax> initializers;
        auto const value_type{named_type("value_type")};
        auto const count{fields.size()};
        for (std::size_t index{}; index < count; ++index) {
            auto const storage{fields[index].storage};
            auto const field{fields[index].member};
            if (!storage.value && fields[index].kind != schema::ArgumentKind::excluded) {
                initializers.push_back(designated_initializer(
                    members.name[field],
                    template_call(member_name(named("take"), "template operator()"),
                                  {literal(index)})));
            }
        }
        auto const factory{lambda({},
                                  {parameter("auto", initializers.empty() ? "" : "take")},
                                  block({return_stmt(init_list(initializers, value_type))}))};
        auto const construct{template_call(
            type_reference(named_type("ioj::s7::construct_record", NameOrigin::global)),
            {type_reference(value_type)},
            {named("ctx"), factory})};
        return header_function(add_function({
            .name = name("construct"),
            .return_type =
                template_type(named_type("ioj::s7::ReadResult", NameOrigin::global), {value_type}),
            .parameters = {parameter("DecodeContext", "ctx")},
            .implementation = {.kind = FunctionImplementationKind::body,
                               .body = {return_stmt(construct)}},
            .receiver = FunctionReceiver::static_,
            .flags = FunctionDefinition::header_definition,
        }));
    }
};

} // namespace

auto lower_record_reader(LoweringContext& ctx,
                         DeclarationHandle const record,
                         DeclarationEmission& emission) -> DiagnosticId {
    if (auto error{RecordReaderLowering{ctx.ir}.lower(ctx, record, emission)}; error.value) {
        return error;
    }

    return {};
}

} // namespace lispb::cpp::detail
