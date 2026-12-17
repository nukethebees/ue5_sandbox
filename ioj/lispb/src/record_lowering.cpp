#include "declaration_emission.h"
#include "enum_accessor_lowering.h"
#include "lowering.h"
#include "lowering_context.h"
#include "lowering_utils.h"
#include "record_group_lowering.h"
#include "record_reader_lowering.h"
#include <ioj/expected.h>

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/diagnostics.h>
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
    auto lower_record(LoweringContext& ctx, DeclarationHandle schema)
        -> ErrorOr<DeclarationEmission> {
        using Result = ErrorOr<DeclarationEmission>;

        auto result_result{record_node(ctx, schema)};
        if (!result_result) {
            return ioj::err<Result>(result_result.error());
        }
        auto result{DeclarationEmission{.header = {*result_result}}};
        auto const& records{ctx.declarations.records};
        auto const row{records.index(schema)};
        if (auto const policy{records.constraint_policy[row]}) {
            auto const name{ctx.text(records.name[row])};
            auto const constrained{template_type(
                named_type("ioj::ConstrainedValue",
                           NameOrigin::global,
                           {dependency("ioj::ConstrainedValue", "ioj/constrained_value.h")}),
                {named_type(name + "Value"), reference_type(intern_type(ctx.text(*policy)))})};
            result.header.push_back(using_declaration(records.name[row], constrained));
        }
        if (records.s7_projection[schema]) {
            if (auto error{lower_record_reader(ctx, schema, result)}; error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }
        }
        return ioj::ok<Result>(std::move(result));
    }
  private:
    auto record_node(LoweringContext& ctx, DeclarationHandle record_id) -> ErrorOr<NodeId> {
        using Result = ErrorOr<NodeId>;

        auto const& records{ctx.declarations.records};
        auto const& record_members{ctx.declarations.child_occurrences};
        auto const row{records.index(record_id)};
        auto const name{ctx.text(records.name[row]) +
                        (records.constraint_policy[row] ? "Value" : "")};
        auto members{node_list()};
        auto lower_record_groups_result{lower_record_groups(ctx, record_id, named_type(name))};
        if (!lower_record_groups_result) {
            return ioj::err<Result>(lower_record_groups_result.error());
        }
        members.append(*lower_record_groups_result);
        if (records.generate_member_names[row]) {
            std::vector<Syntax> names;
            for (auto const field : ctx.declarations.items(records.members[row])) {
                names.push_back(string_literal(record_members.name[field]));
            }
            auto const array_type{template_type(
                std_types().array,
                {std_types().string_view, intern_type(std::to_string(names.size()))})};
            members.add(constexpr_member(array_type, store_text("member_names"), init_list(names)),
                        2);
        }

        if (records.comparison[row] != lispb::LanguageKeyword::none) {
            auto const three_way{records.comparison[row] == lispb::LanguageKeyword::three_way};
            FunctionDefinition const comparison{
                .name = this->name(three_way ? "operator<=>" : "operator=="),
                .return_type = three_way ? intern_type("auto", {dependency("auto", "compare")})
                                         : std_types().bool_,
                .parameters = {parameter(name + " const&", "")},
                .implementation = {.kind = FunctionImplementationKind::defaulted},
                .receiver = FunctionReceiver::const_};
            members.add(header_function(add_function(comparison)));
        }
        for (auto function_id : ctx.declarations.items(records.functions[row])) {
            auto lower_schema_function_result{lower_schema_function(ctx, function_id)};
            if (!lower_schema_function_result) {
                return ioj::err<Result>(lower_schema_function_result.error());
            }
            members.add(header_function(add_function(*lower_schema_function_result)));
        }
        if (records.comparison[row] != lispb::LanguageKeyword::none ||
            !records.functions[row].empty()) {
            members.new_lines(2);
        }
        std::vector<EnumAccessorMember> keyed_members;
        for (auto const member : ctx.declarations.items(records.members[row])) {
            if (auto const key{record_members.enum_accessor[member]}) {
                keyed_members.push_back(
                    {*key, record_members.name[member], lower_member_type(ctx, member)});
            }
        }
        members.append(lower_enum_accessors(ctx, keyed_members, false));
        for (auto const member : ctx.declarations.items(records.members[row])) {
            auto const member_row{record_members.index(member)};
            auto const initializer{record_members.initializer[member_row]};
            auto const type{lower_member_type(ctx, member)};
            std::optional<Syntax> default_syntax{};
            if (initializer.kind != InitializerKind::absent) {
                auto lower_initializer_result{lower_initializer(ctx, initializer, type)};
                if (!lower_initializer_result) {
                    return ioj::err<Result>(lower_initializer_result.error());
                }
                default_syntax = std::optional<Syntax>{*lower_initializer_result};
            }
            members.add(instance_member(type, record_members.name[member_row], default_syntax), 1);
        }
        auto const created_record{add_record({.name = this->name(store_text(name)),
                                              .children = members.build(),
                                              .export_specifier = records.export_specifier[row]})};
        return ioj::ok<Result>(created_record);
    }
};

} // namespace

auto lower_record(LoweringContext& ctx, DeclarationHandle schema) -> ErrorOr<DeclarationEmission> {
    return RecordLowering{ctx.ir}.lower_record(ctx, schema);
}

} // namespace lispb::cpp::detail
