#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/union_schemas.h>
#include <lispb/strings.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class UnionLowering : public CppIRBuilder {
  public:
    explicit UnionLowering(CppIR& ir)
        : CppIRBuilder{ir} {}
    auto lower_union(LoweringContext& ctx, DeclarationHandle schema) -> DeclarationEmission {
        return {.header = {union_node(ctx, schema)}};
    }
  private:
    auto union_node(LoweringContext& ctx, DeclarationHandle schema) -> NodeId {
        auto const& unions{ctx.declarations.unions};
        auto const& schemas{ctx.declarations.child_occurrences};
        auto const row{unions.index(schema)};
        auto alternatives{node_list()};
        for (auto const alternative : ctx.declarations.items(unions.alternatives[row])) {
            auto const alternative_row{schemas.index(alternative)};
            alternatives.add(instance_member(lower_member_type(ctx, alternative),
                                             schemas.name[alternative_row]));
        }
        auto const created_record{add_record({.name = this->name(unions.name[row]),
                                              .kind = lispb::LanguageKeyword::union_,
                                              .children = alternatives.build(),
                                              .export_specifier = unions.export_specifier[row]})};
        return created_record;
    }
};

} // namespace

auto lower_union(LoweringContext& ctx, DeclarationHandle schema) -> DeclarationEmission {
    return UnionLowering{ctx.ir}.lower_union(ctx, schema);
}

} // namespace lispb::cpp::detail
