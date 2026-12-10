#include "single_allocation_soa_model.h"

#include "lowering_context.h"

#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/soa_member_kind.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>

#include <cstddef>
#include <optional>
#include <string>

namespace lispb::codegen::detail {
auto schema_namespace(LoweringContext& ctx, DeclarationHandle schema) -> std::string {
    auto const scoped{ctx.for_declaration(schema)};
    auto const& decls{ctx.declarations};
    auto const& settings{decls.module_settings_store};
    auto const namespace_name{settings.namespace_name[decls.module_settings(scoped.module)]};
    return (namespace_name ? ctx.text(*namespace_name) + "::" : "") +
           soa_namespace_name(ctx.text(decls.soas.name[schema]));
}

auto build_single_allocation_model(LoweringContext& ctx, DeclarationHandle schema)
    -> SingleAllocationModel {
    SingleAllocationModel model{schema, {}};
    auto collect = [&](auto&& self, DeclarationHandle current, std::string const& prefix) -> void {
        auto const local{ctx.for_declaration(current)};
        auto const& members{ctx.declarations.soa_members};
        for (auto member : ctx.declarations.items(ctx.declarations.soas.members[current])) {
            auto const name{prefix + ctx.text(members.name[member])};
            if (members.kind[member] == SoaMemberKind::nested) {
                self(self, local.nested_declaration(member), name + "_");
            } else {
                model.columns.push_back({name, local.resolve(members.type[member])});
            }
        }
    };
    collect(collect, schema, "");
    return model;
}

} // namespace lispb::codegen::detail
