#include "lowered_soa.h"
#include "lowering_context.h"
#include "single_allocation_soa_emission.h"
#include "single_allocation_soa_model.h"

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/soa_member_kind.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/strings.h>

#include <format>
#include <string>

namespace lispb::cpp::detail {
namespace {

class SingleAllocationLowering : public CppIRBuilder {
  public:
    explicit SingleAllocationLowering(CppIR& ir)
        : CppIRBuilder{ir} {}
    auto lower_single_allocation(LoweringContext& ctx, DeclarationHandle schema) -> LoweredSoa {
        auto const model{build_single_allocation_model(ctx, schema)};
        auto const& soas{ctx.declarations.soas};
        auto const row{soas.index(schema)};
        auto const namespace_name{store_text(soa_namespace_name(ctx.text(soas.name[row])))};
        auto result{node_list()};
        auto source{node_list()};
        auto view_source{node_list()};
        auto views{node_list()};
        auto declarations{node_list()};
        declarations.add(forward_declaration(store_text("Schema"))).new_lines(1);
        auto const resolved{emit_resolved_views(ctx, model, view_source, declarations)};
        views.append(declarations.build()).new_lines(2).append(resolved).new_lines(2);
        views.append(emit_single_allocation_layout(ctx, model)).new_lines(2);
        views.append(emit_compact_views(ctx, model, view_source));
        result.add(namespace_node(namespace_name, views.build()));
        auto const source_views{view_source.build()};
        if (!source_views.empty()) {
            source.add(namespace_node(namespace_name, source_views)).new_lines(2);
        }
        if (soas.layout_only[row]) {
            return {result.build(), source.build()};
        }
        result.new_lines(2);
        result.add(block_comment("****************************************"))
            .new_lines(1)
            .add(line_comment("Owner"))
            .new_lines(1)
            .add(block_comment("****************************************"))
            .new_lines(1);
        auto const count{ctx.declarations.items(soas.members[row]).size()};
        result
            .add(line_comment(
                std::format("Columns ({} logical, {} physical):", count, model.columns.size())))
            .new_lines(1);
        describe_columns(ctx, schema, result, "");
        result.add(emit_single_allocation_container(ctx, model, source));

        return {result.build(), source.build()};
    }

  private:
    void describe_columns(LoweringContext& ctx,
                          DeclarationHandle schema,
                          NodeListBuilder& result,
                          std::string const& indent) {
        auto const local{ctx.for_declaration(schema)};
        auto const& soas{ctx.declarations.soas};
        auto const& members{ctx.declarations.soa_members};
        for (auto member : ctx.declarations.items(soas.members[schema])) {
            auto label{indent + ctx.text(members.name[member]) + ":"};
            if (members.kind[member] != SoaMemberKind::nested) {
                result
                    .add(line_comment(std::format(
                        "{} {}", label, type_spelling(local.resolve(members.type[member])))))
                    .new_lines(1);
                continue;
            }
            auto const child{local.nested_declaration(member)};
            if (auto const equivalent{soas.equivalent_type[child]}) {
                auto const nested{ctx.for_declaration(child)};
                label += std::format(" {}", type_spelling(nested.resolve(*equivalent)));
                auto const fields{ctx.declarations.items(soas.members[child])};
                std::string scalar;
                for (auto field : fields) {
                    if (members.kind[field] == SoaMemberKind::nested) {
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
};

} // namespace

auto lower_single_allocation(LoweringContext& ctx, DeclarationHandle schema) -> LoweredSoa {
    return SingleAllocationLowering{ctx.ir}.lower_single_allocation(ctx, schema);
}

} // namespace lispb::cpp::detail
