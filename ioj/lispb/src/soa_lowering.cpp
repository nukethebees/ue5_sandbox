#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"
#include "soa_api.h"
#include "soa_receiver.h"
#include <ioj/expected.h>

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_body_layout.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/nodes.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/soa_mask_dimension_schemas.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <cstddef>
#include <format>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class SoaLowering : public CppIRBuilder {
  public:
    explicit SoaLowering(CppIR& ir)
        : CppIRBuilder{ir} {}
    auto lower_soa_declaration(LoweringContext& ctx, DeclarationHandle schema)
        -> ErrorOr<DeclarationEmission> {
        using Result = ErrorOr<DeclarationEmission>;

        auto header{node_list()};
        auto const masks{field_mask_nodes(ctx, schema)};
        if (!masks.empty()) {
            header.new_lines(2).append(masks).new_lines(2);
        }
        auto const& soas{ctx.declarations.soas};
        auto const row{soas.index(schema)};
        auto const namespace_name{store_text(soa_namespace_name(ctx.text(soas.name[row])))};
        auto source{node_list()};
        auto view_source{node_list()};
        auto views{node_list()};
        auto declarations{node_list()};
        declarations.add(forward_declaration(name("Schema"))).new_lines(1);
        auto resolved_result{emit_resolved_views(ctx, schema, view_source, declarations)};
        if (!resolved_result) {
            return ioj::err<Result>(resolved_result.error());
        }
        auto const resolved{(*resolved_result)};
        views.append(declarations.build()).new_lines(2).append(resolved).new_lines(2);
        auto const physical_count{emit_layout(ctx, schema, views)};
        views.new_lines(2);
        auto emit_compact_views_result{emit_compact_views(ctx, schema, view_source)};
        if (!emit_compact_views_result) {
            return ioj::err<Result>(emit_compact_views_result.error());
        }
        views.append((*emit_compact_views_result));
        header.add(namespace_node(namespace_name, views.build()));
        auto const source_views{view_source.build()};
        if (!source_views.empty()) {
            source.add(namespace_node(namespace_name, source_views)).new_lines(2);
        }
        header.new_lines(2).append(section_header("Owner")).new_lines(1);
        auto const count{ctx.declarations.items(soas.members[row]).size()};
        header
            .add(line_comment(
                std::format("Columns ({} logical, {} physical):", count, physical_count)))
            .new_lines(1);
        describe_columns(ctx, schema, header, "");
        auto emit_container_result{emit_container(ctx, schema, source)};
        if (!emit_container_result) {
            return ioj::err<Result>(emit_container_result.error());
        }
        header.add((*emit_container_result));
        return ioj::ok<Result>(DeclarationEmission{
            .header = header.build(), .source = source.build(), .format_generated = true});
    }
  private:
    auto schema_namespace(LoweringContext& ctx, DeclarationHandle schema) -> std::string {
        auto const scoped{ctx.for_declaration(schema)};
        auto const& decls{ctx.declarations};
        auto const& settings{decls.module_settings_store};
        auto const namespace_name{settings.namespace_name[decls.module_settings(scoped.module)]};
        return (namespace_name ? ctx.text(*namespace_name) + "::" : "") +
               soa_namespace_name(ctx.text(decls.soas.name[schema]));
    }

    void describe_columns(LoweringContext& ctx,
                          DeclarationHandle schema,
                          NodeListBuilder& result,
                          std::string const& indent) {
        auto const local{ctx.for_declaration(schema)};
        auto const& soas{ctx.declarations.soas};
        auto const& members{ctx.declarations.soa_members};
        for (auto member : ctx.declarations.items(soas.members[schema])) {
            auto label{indent + ctx.text(members.name[member]) + ":"};
            auto const child{local.nested_declaration(member)};
            if (!child.value) {
                result
                    .add(line_comment(std::format(
                        "{} {}", label, type_spelling(local.resolve(members.type[member])))))
                    .new_lines(1);
                continue;
            }
            if (auto const equivalent{soas.equivalent_type[child]}) {
                auto const nested{ctx.for_declaration(child)};
                label += std::format(" {}", type_spelling(nested.resolve(*equivalent)));
                auto const fields{ctx.declarations.items(soas.members[child])};
                std::string scalar;
                for (auto field : fields) {
                    if (nested.nested_declaration(field).value) {
                        scalar.clear();
                        break;
                    }
                    auto const type{type_spelling(nested.resolve(members.type[field]))};
                    if (!scalar.empty() && scalar != type) {
                        scalar.clear();
                        break;
                    }
                    scalar = type;
                }
                if (!scalar.empty()) {
                    result
                        .add(
                            line_comment(std::format("{} ({} x {})", label, fields.size(), scalar)))
                        .new_lines(1);
                    continue;
                }
            }
            result.add(line_comment(label)).new_lines(1);
            describe_columns(ctx, child, result, indent + "  ");
        }
    }
    auto emit_resolved_views(LoweringContext& ctx,
                             DeclarationHandle schema,
                             NodeListBuilder& source,
                             NodeListBuilder& declarations) -> ErrorOr<Nodes> {
        using Result = ErrorOr<Nodes>;

        auto result{node_list()};
        auto emit_pointer_views_result{emit_pointer_views(ctx, schema, source, declarations)};
        if (!emit_pointer_views_result) {
            return ioj::err<Result>(emit_pointer_views_result.error());
        }
        result
            .add(using_import(
                named_type("ioj::soa_storage_detail::ColumnReceiver", NameOrigin::global)))
            .new_lines(2)
            .append(section_header("Columns"))
            .new_lines(1)
            .add(schema_columns(ctx, schema))
            .new_lines(1)
            .add(using_declaration(store_text("Pointers"), named_type("Columns::pointers")))
            .new_lines(2)
            .add(schema_node(ctx, schema))
            .new_lines(2)
            .append((*emit_pointer_views_result));
        return ioj::ok<Result>(result.build());
    }
    auto emit_compact_views(LoweringContext& ctx, DeclarationHandle schema, NodeListBuilder& source)
        -> ErrorOr<Nodes> {
        using Result = ErrorOr<Nodes>;

        auto result{node_list()};
        result.append(section_header("Compact views")).new_lines(1);
        for (bool const is_const : {true, false}) {
            std::string const name{is_const ? "CompactConstView" : "CompactView"};
            auto const receiver{is_const ? SoaReceiver::const_view : SoaReceiver::mutable_view};
            auto const base{view_base(ctx, schema, receiver, name, false)};
            auto children{node_list()};
            children.add(using_import(named_type("implementation_type::implementation_type")))
                .new_lines(1);
            auto api_result{lower_soa_api(ctx, schema, receiver, name)};
            if (!api_result) {
                return ioj::err<Result>(api_result.error());
            }
            auto api{(*api_result)};
            children.append(api.header);
            if (!api.source.empty()) {
                source.append(api.source).new_lines(2);
            }
            auto const record_id{add_record(
                {.name = this->name(store_text(name)),
                 .children = children.build(),
                 .bases = {base},
                 .export_specifier =
                     ctx.declarations.soas.export_specifier[ctx.declarations.soas.index(schema)]})};
            result.add(record_id).new_lines(1).append(view_validation_nodes(name)).new_lines(1);
        }
        return ioj::ok<Result>(result.build());
    }
    auto emit_container(LoweringContext& ctx, DeclarationHandle schema, NodeListBuilder& source)
        -> ErrorOr<NodeId> {
        using Result = ErrorOr<NodeId>;

        auto const& soas{ctx.declarations.soas};
        auto const owner_name{soas.name[soas.index(schema)]};
        auto const scope{schema_namespace(ctx, schema)};
        auto children{node_list()};
        auto const owner{template_type(
            named_type(
                "ioj::soa::Owner", NameOrigin::global, {dependency("Owner", "ioj/soa/storage.h")}),
            {named_type(scope + "::CompactView", NameOrigin::global),
             named_type(scope + "::CompactConstView", NameOrigin::global)})};
        auto const base{
            soa_row_operations(ctx, schema, SoaReceiver::owner, ctx.text(owner_name), owner)};
        children.add(using_import(named_type("implementation_type::implementation_type")))
            .new_lines(1);
        auto lower_soa_api_result{
            lower_soa_api(ctx, schema, SoaReceiver::owner, ctx.text(owner_name))};
        if (!lower_soa_api_result) {
            return ioj::err<Result>(lower_soa_api_result.error());
        }
        auto api{(*lower_soa_api_result)};
        children.append(api.header);
        source.append(api.source).new_lines(2);
        auto const created_record{
            add_record({.name = this->name(owner_name),
                        .children = children.build(),
                        .bases = {base},
                        .export_specifier = soas.export_specifier[soas.index(schema)]})};
        return ioj::ok<Result>(created_record);
    }
    /* **************************************** */
    // Construction helpers
    /* **************************************** */
    auto adjacent(Nodes const& nodes) -> Nodes {
        auto result{node_list()};
        auto const count{nodes.size()};
        for (std::size_t index{}; index < count; ++index) {
            result.add(nodes[index]);
            if (index + 1 < count) {
                result.new_lines(1);
            }
        }
        return result.build();
    }
    auto section_header(std::string_view title) -> Nodes {
        return adjacent({block_comment("****************************************"),
                         line_comment(title),
                         block_comment("****************************************")});
    }
    auto schema_columns(LoweringContext& ctx, DeclarationHandle schema) -> NodeId {
        auto const& members{ctx.declarations.soa_members};
        std::vector<CppTypeId> types;
        for (auto member : ctx.declarations.items(ctx.declarations.soas.members[schema])) {
            if (auto const child{ctx.for_declaration(schema).nested_declaration(member)};
                child.value) {
                types.push_back(template_type(
                    named_type("ioj::soa_storage_detail::NestedColumn", NameOrigin::global),
                    {named_type(schema_namespace(ctx, child) + "::Schema", NameOrigin::global)}));
            } else {
                types.push_back(ctx.for_declaration(schema).resolve(members.type[member]));
            }
        }
        return using_declaration(
            store_text("Columns"),
            template_type(
                named_type("ioj::soa_storage_detail::SchemaColumns",
                           NameOrigin::global,
                           {dependency("SchemaColumns", "ioj/single_allocation/column_types.h")}),
                types));
    }
    auto emit_layout(LoweringContext& ctx, DeclarationHandle schema, NodeListBuilder& views)
        -> std::size_t {
        auto const base{template_type(
            named_type("Pointers::apply"),
            {named_type("ioj::single_allocation_layout::ColumnLayouts",
                        NameOrigin::global,
                        {dependency("ColumnLayouts", "ioj/single_allocation/layout.h")})})};
        auto children{node_list()};
        auto body{node_list()};
        std::vector<Syntax> arguments;
        auto collect = [&](auto&& self,
                           DeclarationHandle current,
                           std::string const& prefix,
                           Expr receiver) -> void {
            auto const& members{ctx.declarations.soa_members};
            for (auto member : ctx.declarations.items(ctx.declarations.soas.members[current])) {
                auto const name{ctx.text(members.name[member])};
                if (auto const child{ctx.for_declaration(current).nested_declaration(member)};
                    child.value) {
                    auto const group{std::format("{}{}_view", prefix, name)};
                    body.add(variable("auto const&", group, member_call(receiver, name)));
                    self(self, child, std::format("{}{}_", prefix, name), named(group));
                } else {
                    if (!arguments.empty()) {
                        children.new_lines(1);
                    }
                    children.add(constexpr_member(std_types().size_t,
                                                  store_text(prefix + name + "_column"),
                                                  literal(arguments.size())));
                    arguments.push_back(member_call(receiver, name));
                }
            }
        };
        collect(collect, schema, "", named("source"));
        body.add(return_stmt(call(this->name("func"), arguments)));
        FunctionDefinition const function{
            .name = this->name("with_columns"),
            .return_type = intern_type("auto"),
            .parameters = {parameter("Columns const&", "source"), parameter("Func&&", "func")},
            .implementation = {.kind = FunctionImplementationKind::body, .body = body.build()},
            .receiver = FunctionReceiver::static_,
            .flags = FunctionDefinition::inline_header_definition,
            .template_declaration =
                template_declaration({type_template_parameter(store_text("Columns")),
                                      type_template_parameter(store_text("Func"))})};
        children.new_lines(1).add(header_function(add_function(function)));
        auto const layout{add_record({.name = this->name(store_text("Layout")),
                                      .children = children.build(),
                                      .bases = {base}})};
        views.append(section_header("Layout")).new_lines(1).add(layout);
        return arguments.size();
    }
    auto schema_node(LoweringContext& ctx, DeclarationHandle schema) -> NodeId {
        auto const& members{ctx.declarations.soa_members};
        auto children{node_list()};
        std::size_t index{};
        for (auto member : ctx.declarations.items(ctx.declarations.soas.members[schema])) {
            auto const access{template_call(scope_name(named_type("Columns"), "column"),
                                            {literal(std_types().size_t, std::to_string(index))},
                                            {named("self")})};
            FunctionDefinition const accessor{
                .name = this->name(members.name[member]),
                .return_type = intern_type("auto"),
                .parameters = {parameter(
                    decorate_type(named_type("ColumnReceiver"), "this ", " auto&&"), "self")},
                .implementation = {.kind = FunctionImplementationKind::body,
                                   .body = {return_stmt(access)}},
                .flags = FunctionDefinition::header_definition,
                .formatting = {.body_layout = FunctionBodyLayout::compact}};
            children.add(header_function(add_function(accessor))).new_lines(1);
            ++index;
        }
        children.append(schema_rows(ctx, schema));
        auto const base{
            template_type(named_type("ioj::soa_storage_detail::ViewTypes",
                                     NameOrigin::global,
                                     {dependency("ViewTypes", "ioj/single_allocation/view.h")}),
                          {named_type("View"),
                           named_type("ConstView"),
                           named_type("CompactView"),
                           named_type("CompactConstView"),
                           named_type("Columns")})};
        return add_record({.name = this->name(store_text("Schema")),
                           .children = children.build(),
                           .bases = {base},
                           .dependencies = child_dependencies(ctx, schema)});
    }
    auto child_dependencies(LoweringContext& ctx, DeclarationHandle schema)
        -> std::vector<TypeDependencyId> {
        std::vector<TypeDependencyId> deps;
        for (auto member : ctx.declarations.items(ctx.declarations.soas.members[schema])) {
            auto const child{ctx.for_declaration(schema).nested_declaration(member)};
            if (!child.value) {
                continue;
            }
            auto const target{ctx.for_declaration(child).module};
            if (target != ctx.module) {
                deps.push_back(
                    dependency(schema_namespace(ctx, child),
                               source_include(ctx, ctx.declarations.module_settings(target))));
            }
        }
        return deps;
    }
    auto view_base(LoweringContext& ctx,
                   DeclarationHandle schema,
                   SoaReceiver receiver,
                   std::string const& name,
                   bool resolved) -> CppTypeId {
        auto const scope{schema_namespace(ctx, schema)};
        std::vector<CppTypeId> args{named_type(scope + "::Schema", NameOrigin::global)};
        if (!resolved) {
            args.push_back(named_type(scope + "::Layout", NameOrigin::global));
        }
        args.push_back(intern_type(receiver == SoaReceiver::const_view ? "true" : "false"));
        auto const base{template_type(
            named_type(resolved ? "ioj::soa_storage_detail::ResolvedView"
                                : "ioj::soa_storage_detail::CompactView",
                       NameOrigin::global,
                       {dependency(resolved ? "ResolvedView" : "CompactView",
                                   resolved ? "ioj/single_allocation/view.h"
                                            : "ioj/single_allocation/compact_view.h")}),
            args)};
        return soa_row_operations(ctx, schema, receiver, name, base);
    }
    auto emit_pointer_views(LoweringContext& ctx,
                            DeclarationHandle schema,
                            NodeListBuilder& source,
                            NodeListBuilder& declarations) -> ErrorOr<Nodes> {
        using Result = ErrorOr<Nodes>;

        for (auto view_name : {"View", "ConstView", "CompactView", "CompactConstView"}) {
            declarations.add(forward_declaration(name(view_name))).new_lines(1);
        }
        auto result{node_list()};
        result.append(section_header("Views")).new_lines(1);
        for (bool const is_const : {true, false}) {
            std::string const name{is_const ? "ConstView" : "View"};
            auto const receiver{is_const ? SoaReceiver::const_view : SoaReceiver::mutable_view};
            auto const base{view_base(ctx, schema, receiver, name, true)};
            auto wrapper{node_list()};
            wrapper.add(using_import(named_type("implementation_type::implementation_type")))
                .new_lines(1);
            auto api_result{lower_soa_api(ctx, schema, receiver, name)};
            if (!api_result) {
                return ioj::err<Result>(api_result.error());
            }
            auto api{(*api_result)};
            wrapper.append(api.header);
            if (!api.source.empty()) {
                source.append(api.source).new_lines(1);
            }
            auto const type{add_record({.name = this->name(store_text(name)),
                                        .children = wrapper.build(),
                                        .bases = {base}})};
            result.add(type).new_lines(1);
        }
        return ioj::ok<Result>(result.build());
    }
    auto view_validation_nodes(std::string const& name) -> Nodes {
        auto const validation{
            template_id(type_reference(named_type("ioj::soa_storage_detail::validate_compact_view",
                                                  NameOrigin::global)),
                        {type_reference(named_type(name))})};
        return {static_assertion(call(validation))};
    }
    auto mask_field_width(LoweringContext& ctx, SoaMemberId member) -> Expr {
        auto const& decls{ctx.declarations};
        auto const& members{decls.soa_members};
        auto const& dimensions{decls.soa_mask_dimensions};
        auto const selected{decls.items(members.mask_dimensions[members.index(member)])};
        if (selected.empty()) {
            return literal(1);
        }
        Expr result;
        for (auto const dimension : selected) {
            auto const extent{parenthesized(
                raw_expr(std_types().size_t, dimensions.extent[dimensions.index(dimension)]))};
            result = result ? binary(BinaryOperator::multiply, result, extent) : extent;
        }
        return result;
    }
    auto mask_index_expression(LoweringContext& ctx, SoaMemberId member) -> Expr {
        auto const& decls{ctx.declarations};
        auto const& members{decls.soa_members};
        auto const& dimensions{decls.soa_mask_dimensions};
        auto const selected{decls.items(members.mask_dimensions[members.index(member)])};
        auto const count{selected.size()};
        Expr result;
        for (std::size_t index{}; index < count; ++index) {
            auto term{named(dimensions.index_name[dimensions.index(selected[index])])};
            for (auto extent_index{index + 1}; extent_index < count; ++extent_index) {
                term =
                    binary(BinaryOperator::multiply,
                           term,
                           raw_expr(std_types().size_t,
                                    dimensions.extent[dimensions.index(selected[extent_index])]));
            }
            result = index == 0 ? term : binary(BinaryOperator::add, result, term);
        }
        return result;
    }
    auto field_mask_nodes(LoweringContext& ctx, DeclarationHandle schema) -> Nodes {
        auto const& decls{ctx.declarations};
        auto const& soas{decls.soas};
        auto const& members{decls.soa_members};
        auto const& dimensions{decls.soa_mask_dimensions};
        auto const row{soas.index(schema)};
        if (!soas.field_mask_name[row].has_value()) {
            return {};
        }

        auto const mask_name{*soas.field_mask_name[row]};
        auto const enum_name{ctx.text(*soas.field_enum_name[row])};
        auto const selected{decls.items(soas.members[row])};
        auto const uint8_type{std_types().u8};
        auto const int32_type{std_types().i32};
        auto const enum_type{intern_type(enum_name)};
        std::vector<EnumValueId> values;
        std::optional<Expr> previous;
        Expr previous_width;
        auto next_value = [&] {
            return previous ? binary(BinaryOperator::add,
                                     static_cast_expr(uint8_type, *previous),
                                     previous_width)
                            : literal(0);
        };
        for (auto const member : selected) {
            auto const member_row{members.index(member)};
            if (!members.mask_field[member_row]) {
                continue;
            }
            auto const name{title_case_identifier(ctx.text(members.name[member_row]))};
            values.push_back(enumerator(store_text(name), next_value()));
            previous = reference(this->name(name), enum_type);
            previous_width = mask_field_width(ctx, member);
        }
        values.push_back(enumerator(store_text("Count"), next_value()));

        auto const field_count{
            static_cast_expr(std_types().size_t, scope_member(enum_type, "Count"))};
        auto const base{
            template_type(named_type("ioj::FieldMask",
                                     NameOrigin::global,
                                     {dependency("ioj::FieldMask", "ioj/field_mask.h")}),
                          {type_reference(enum_type), field_count})};
        auto children{node_list()};
        children.add(using_declaration(store_text("Base"), base))
            .add(using_import(named_type("Base::Base")));

        for (auto const member : selected) {
            auto const member_row{members.index(member)};
            auto const selected_dimensions{decls.items(members.mask_dimensions[member_row])};
            if (!members.mask_field[member_row] || selected_dimensions.empty()) {
                continue;
            }
            auto const name{ctx.text(members.name[member_row])};
            std::vector<FunctionParameterId> parameters;
            for (auto const dimension : selected_dimensions) {
                parameters.push_back(parameter(decorate_type(std_types().i32, "", " const"),
                                               dimensions.index_name[dimensions.index(dimension)]));
            }
            FunctionDefinition const function{
                .name = this->name(name + "_field"),
                .return_type = enum_type,
                .return_syntax = ReturnSyntax::trailing,
                .parameters = {parameters.begin(), parameters.end()},
                .implementation =
                    {.kind = FunctionImplementationKind::body,
                     .body = {return_stmt(static_cast_expr(
                         enum_type,
                         binary(
                             BinaryOperator::add,
                             static_cast_expr(int32_type,
                                              scope_member(enum_type, title_case_identifier(name))),
                             mask_index_expression(ctx, member))))}},
                .exception_specification = {.kind = FunctionExceptionKind::noexcept_},
                .receiver = FunctionReceiver::static_,
                .flags = FunctionDefinition::nodiscard_constexpr_header_definition,
                .formatting = {.body_layout = FunctionBodyLayout::compact}};
            children.new_lines(1).add(header_function(add_function(function)));
        }

        auto const mask{add_record(
            {.name = this->name(mask_name), .children = children.build(), .bases = {base}})};

        auto const mask_type{named_type(ctx.text(mask_name))};
        auto result{node_list()};
        result.add(enumeration(*soas.field_enum_name[row], uint8_type, values))
            .new_lines(1)
            .add(mask)
            .add(static_assertion(binary(BinaryOperator::equal,
                                         sizeof_type(mask_type),
                                         sizeof_type(nested_type(mask_type, "storage_type")))))
            .add(static_assertion(reference(
                type_reference(template_type(std_types().is_trivially_copyable_v, {mask_type})),
                std_types().bool_)));
        return result.build();
    }
};

} // namespace

auto lower_soa_declaration(LoweringContext& ctx, DeclarationHandle schema)
    -> ErrorOr<DeclarationEmission> {
    return SoaLowering{ctx.ir}.lower_soa_declaration(ctx, schema);
}

} // namespace lispb::cpp::detail
