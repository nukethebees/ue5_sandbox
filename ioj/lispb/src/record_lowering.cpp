#include "declaration_emission.h"
#include "enum_accessor_lowering.h"
#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"
#include "record_group_lowering.h"
#include "record_reader_lowering.h"

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/strings.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class RecordLowering : public CppIRBuilder {
  public:
    explicit RecordLowering(CppIR& ir)
        : CppIRBuilder{ir} {}
    auto lower_record(LoweringContext& ctx, DeclarationHandle schema) -> DeclarationEmission {
        auto result{DeclarationEmission{.header = {record_node(ctx, schema)}}};
        auto const& records{ctx.declarations.records};
        if (auto const policy{records.constraint_policy[schema]}) {
            auto const name{ctx.text(records.name[schema])};
            auto const constrained{template_type(
                named_type("ioj::ConstrainedValue",
                           NameOrigin::global,
                           {dependency("ioj::ConstrainedValue", "ioj/constrained_value.h")}),
                {named_type(name + "Value"), reference_type(intern_type(ctx.text(*policy)))})};
            result.header.push_back(using_declaration(records.name[schema], constrained));
        }
        if (records.s7_projection[schema]) {
            lower_record_reader(ctx, schema, result);
        }
        return result;
    }
  private:
    auto record_node(LoweringContext& ctx, DeclarationHandle record_id) -> NodeId {
        auto const& records{ctx.declarations.records};
        auto const& record_members{ctx.declarations.child_occurrences};
        auto const name{ctx.text(records.name[record_id]) +
                        (records.constraint_policy[record_id] ? "Value" : "")};
        auto members{node_list()};
        members.append(lower_record_groups(ctx, record_id, named_type(name)));
        if (records.generate_member_names[record_id]) {
            std::vector<Syntax> names;
            for (auto const field : ctx.declarations.items(records.members[record_id])) {
                names.push_back(string_literal(record_members.name[field]));
            }
            auto const array_type{template_type(
                std_types().array,
                {std_types().string_view, intern_type(std::to_string(names.size()))})};
            members.add(constexpr_member(array_type, store_text("member_names"), init_list(names)),
                        2);
        }

        if (records.comparison[record_id] != lispb::LanguageKeyword::none) {
            auto const three_way{records.comparison[record_id] ==
                                 lispb::LanguageKeyword::three_way};
            FunctionDefinition const comparison{
                .name = this->name(three_way ? "operator<=>" : "operator=="),
                .return_type = three_way ? intern_type("auto", {dependency("auto", "compare")})
                                         : std_types().bool_,
                .parameters = {parameter(name + " const&", "")},
                .implementation = {.kind = FunctionImplementationKind::defaulted},
                .receiver = FunctionReceiver::const_};
            members.add(header_function(add_function(comparison)));
        }
        for (auto function_id : ctx.declarations.items(records.functions[record_id])) {
            members.add(header_function(add_function(lower_schema_function(ctx, function_id))));
        }
        if (records.comparison[record_id] != lispb::LanguageKeyword::none ||
            !records.functions[record_id].empty()) {
            members.new_lines(2);
        }
        std::map<ChildOccurrenceId, EnumAccessorMember> keyed_members;
        for (auto const member : ctx.declarations.items(records.members[record_id])) {
            if (auto const key{record_members.enum_accessor[member]}) {
                keyed_members[member] = {
                    key->enumerator, record_members.name[member], lower_member_type(ctx, member)};
            }
        }
        members.append(lower_enum_accessors(ctx, record_id, keyed_members, false));
        for (auto const member : ctx.declarations.items(records.members[record_id])) {
            auto const initializer{record_members.initializer[member]};
            auto const type{lower_member_type(ctx, member)};
            std::optional<Syntax> default_syntax{};
            if (initializer.kind != InitializerKind::absent) {
                default_syntax = lower_initializer(ctx, initializer, type);
            }
            members.add(instance_member(type, record_members.name[member], default_syntax), 1);
        }
        auto const created_record{
            add_record({.name = this->name(store_text(name)),
                        .children = members.build(),
                        .export_specifier = records.export_specifier[record_id]})};
        return created_record;
    }
};

} // namespace

auto lower_record(LoweringContext& ctx, DeclarationHandle schema) -> DeclarationEmission {
    return RecordLowering{ctx.ir}.lower_record(ctx, schema);
}

} // namespace lispb::cpp::detail
