#include "record_reader_lowering.h"

#include "declaration_emission.h"
#include "lowering_context.h"
#include "lowering_utils.h"

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/packed_integer_value.h>
#include <lispb/record_fields.h>
#include <lispb/records.h>
#include <lispb/s7_field_options.h>
#include <lispb/schema_indices.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {

namespace {

class RecordReaderLowering : public CppIRBuilder {
  public:
    explicit RecordReaderLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    void lower(LoweringContext& ctx, TypeId const record, DeclarationEmission& emission) {
        auto const& records{ctx.graph.records};

        auto const value_type{named_type(ctx.spelling(record), NameOrigin::global)};

        auto const& s7{*records.s7_projection[record]};
        auto const positional{s7.positional != 0};

        NodeListBuilder schema;
        schema.add(
            constexpr_member(std_types().string_view, store_text("tag"), string_literal(s7.tag)));

        std::vector<Syntax> names;
        std::vector<Syntax> absent;
        NodeListBuilder checks;
        bool projected{};
        bool construct{};

        for (auto const member : records.members(record)) {
            construct |= needs_construction(records, member);
            for (auto const field : records.fields(member)) {
                projected |= field != member;
                auto const& options{records.member_s7[field]};
                if (options.flags.exclude()) {
                    names.push_back(string_literal(""));
                    continue;
                }

                auto const ordinal{names.size()};
                if (allows_none(ctx.ir.strings, ctx.semantic, scheme_default(ctx.graph, field))) {
                    absent.push_back(literal(ordinal));
                }

                if (options.needs_check()) {
                    auto const condition{
                        binary(BinaryOperator::equal, named("I"), literal(ordinal))};
                    auto const check{call(named("check"), constraint_arguments(options))};
                    checks.add(if_stmt(condition, save_nodes({expr_stmt(check)}), true));
                }

                names.push_back(
                    string_literal(scheme_field_name(ctx.ir.strings, records.member_name[field])));
            }
        }

        schema.add(array_member("field_names", std_types().string_view, names));
        if (positional) {
            schema.add(
                constexpr_member(std_types().bool_, store_text("positional"), literal(true)));
        }

        std::vector<CppTypeId> bases;
        if (projected) {
            bases.push_back(projection(ctx, value_type, record));
        }

        auto const metadata{add_record({
            .name = template_id(name("RecordSchema"), {type_reference(value_type)}),
            .children = schema.build(),
            .bases = bases,
            .template_declaration = template_specialization(),
            .dependencies = {store_text("ioj/s7/record_schema.h")},
        })};

        NodeListBuilder declarations;
        if (!absent.empty()) {
            declarations.add(array_member("allows_none", std_types().size_t, absent));
        }

        if (auto body{checks.build()}; !body.empty()) {
            declarations.add(field_checks(std::move(body)));
        }

        if (construct) {
            declarations.add(construction(records, record));
        }

        auto children{declarations.build()};
        auto const s7_namespace{store_text("ioj::s7")};

        if (children.empty()) {
            emission.header_global.push_back(namespace_node(s7_namespace, {metadata}));
            return;
        }

        auto const reader_name{template_id(name("TypeReader"), {type_reference(value_type)})};
        auto const forward{forward_declaration(reader_name, template_specialization())};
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
    }

  private:
    auto projection(LoweringContext& ctx, CppTypeId value_type, TypeId record) -> CppTypeId {
        auto const& records{ctx.graph.records};
        auto const descriptor{[&](std::string_view type) {
            auto const symbol{"ioj::s7::" + std::string{type}};
            return named_type(
                symbol, NameOrigin::global, {store_text("ioj/s7/record_projection.h")});
        }};
        std::vector<CppTypeId> descriptors;

        for (auto const member : records.members(record)) {
            for (auto const field : records.fields(member)) {
                auto const name{records.member_name[field]};
                if (member == field) {
                    descriptors.push_back(template_type(
                        descriptor("DirectField"), {address_of(scope_member(value_type, name))}));
                    continue;
                }

                auto const owner{ctx.resolve(records.member_type[member.value - 1])};
                descriptors.push_back(template_type(
                    descriptor("PackedFieldAccess"),
                    {address_of(scope_member(owner, name)),
                     address_of(scope_member(owner, "set_" + ctx.text(name))),
                     address_of(scope_member(value_type, records.member_name[member]))}));
            }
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

    auto constraint_arguments(S7FieldOptions const& options) -> std::vector<Syntax> {
        std::vector<Syntax> checks;
        auto reference = [&](std::string_view name) {
            return type_reference(named_type("ioj::s7::constraints::" + std::string{name},
                                             NameOrigin::global,
                                             {store_text("ioj/s7/field_constraints.h")}));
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

    auto field_checks(Nodes body) -> NodeId {
        return add_function({
            .name = name("checks"),
            .return_type = std_types().void_,
            .parameters = {parameter("auto&&", "check")},
            .implementation = {.kind = FunctionImplementationKind::body, .body = std::move(body)},
            .receiver = FunctionReceiver::static_,
            .template_declaration = template_declaration(
                {value_template_parameter(std_types().size_t, store_text("I"))}),
        });
    }

    auto construction(Records const& records, TypeId record) -> NodeId {
        std::vector<Syntax> initializers;
        auto const value_type{named_type("value_type")};
        std::size_t ordinal{};

        for (auto const member : records.members(record)) {
            for (auto const field : records.fields(member)) {
                if (field == member && !records.member_s7[field].flags.exclude()) {
                    initializers.push_back(designated_initializer(
                        records.member_name[field],
                        template_call(member_name(named("take"), "template operator()"),
                                      {literal(ordinal)})));
                }
                ++ordinal;
            }
        }

        auto const factory{lambda({parameter("auto", initializers.empty() ? "" : "take")},
                                  save_nodes({return_stmt(init_list(initializers, value_type))}))};
        auto const construct{template_call(
            type_reference(named_type("ioj::s7::construct_record", NameOrigin::global)),
            {type_reference(value_type)},
            {named("ctx"), factory})};

        return add_function({
            .name = name("construct"),
            .return_type =
                template_type(named_type("ioj::s7::ReadResult", NameOrigin::global), {value_type}),
            .parameters = {parameter("DecodeContext", "ctx")},
            .implementation = {.kind = FunctionImplementationKind::body,
                               .body = {return_stmt(construct)}},
            .receiver = FunctionReceiver::static_,
        });
    }
};

} // namespace

void lower_record_reader(LoweringContext& ctx, TypeId const record, DeclarationEmission& emission) {
    RecordReaderLowering{ctx.ir}.lower(ctx, record, emission);
}

} // namespace lispb::cpp::detail
