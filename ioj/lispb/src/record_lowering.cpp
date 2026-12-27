#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/standard_types.h>
#include <lispb/declaration_names.h>
#include <lispb/indices.h>
#include <lispb/initializer.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <optional>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class RecordLowering : public CppIRBuilder {
  public:
    explicit RecordLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto lower_record(LoweringContext& ctx, TypeId schema) -> DeclarationEmission {
        return {.header = {record_node(ctx, schema)}};
    }

  private:
    auto record_node(LoweringContext& ctx, TypeId record_id) -> NodeId {
        auto const& standard{ctx.ir.types.standard_types()};
        auto const& records{ctx.graph.records()};
        auto const row{record_id.record().value()};
        auto const name{pascal_case(ctx.text(ctx.graph.name(record_id)))};
        NodeListBuilder members;

        if (records.generate_member_names[row]) {
            std::vector<Syntax> names;

            for (auto const field : records.members(record_id)) {
                names.push_back(
                    string_literal(store_text(snake_case(ctx.text(records.member_name[field])))));
            }

            auto const array_type{template_type(
                standard.array,
                {type_reference(standard.string_view), literal(static_cast<int>(names.size()))})};
            members.add(constexpr_member(array_type, store_text("member_names"), init_list(names)));
        }

        if (records.comparison[row] != lispb::LanguageKeyword::None) {
            auto const three_way{records.comparison[row] == lispb::LanguageKeyword::ThreeWay};
            FunctionDefinition const comparison{
                .name = this->name(three_way ? "operator<=>" : "operator=="),
                .return_type =
                    three_way ? intern_type("auto", {store_text("compare")}) : standard.bool_,
                .parameters = {parameter(name + " const&", "")},
                .implementation = {.kind = FunctionImplementationKind::defaulted},
                .receiver = FunctionReceiver::const_};
            members.add(add_function(comparison));
        }

        for (auto member : records.members(record_id)) {
            auto const initializer{records.member_initializer[member]};
            auto const type{ctx.resolve(records.member_type[member])};
            std::optional<Syntax> default_syntax{};

            if (initializer.kind != InitializerKind::absent) {
                default_syntax = lower_initializer(ctx.ir, records.initializer_values, initializer);
            }

            members.add(
                instance_member(type,
                                store_text(snake_case(ctx.text(records.member_name[member]))),
                                default_syntax));
        }

        members.append(lower_posts(ctx, record_id));

        auto const created_record{
            add_record({.name = this->name(store_text(name)), .children = members.build()})};
        return created_record;
    }
};

} // namespace

auto lower_record(LoweringContext& ctx, TypeId schema) -> DeclarationEmission {
    return RecordLowering{ctx.ir}.lower_record(ctx, schema);
}

} // namespace lispb::cpp::detail
