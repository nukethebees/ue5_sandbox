#include "record_group_lowering.h"

#include "lowering_utils.h"
#include <ioj/expected.h>

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/unary_operator.h>
#include <lispb/diagnostics.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/physical_type_form.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/type_graph.h>

#include <utility>
#include <vector>

namespace lispb::cpp::detail {
namespace {

struct GroupField {
    CppTypeId type;
    Syntax initializer;
};

class GroupLowering : public CppIRBuilder {
  public:
    explicit GroupLowering(LoweringContext& ctx)
        : CppIRBuilder{ctx.ir}
        , ctx_{ctx} {}

    auto emit(DeclarationHandle record, CppTypeId self, std::optional<schema::TypeId> packed_owner)
        -> ErrorOr<Nodes> {
        using Result = ErrorOr<Nodes>;

        auto result{node_list()};
        auto const& declarations{ctx_.declarations};
        for (auto const& group : declarations.items(declarations.records.groups[record])) {
            auto fields_result{schema::record_group_fields(
                ctx_.diagnostics, ctx_.semantic, ctx_.module, record, group)};
            if (!fields_result) {
                return ioj::err<Result>(fields_result.error());
            }
            auto const fields{(*std::move(fields_result))};
            auto const group_name{title_case_identifier(ctx_.text(group.name))};
            auto const unpack{name("unpack_" + snake_case_type_name(group_name, false))};
            for (auto const read_only : {false, true}) {
                auto const view_name{read_only ? "Const" + group_name : group_name};
                auto members{node_list()};
                std::vector<Syntax> initializers;
                for (auto const& path : fields) {
                    auto field_result{lower_field(path, self, packed_owner, read_only)};
                    if (!field_result) {
                        return ioj::err<Result>(field_result.error());
                    }
                    auto const field{(*field_result)};
                    members.add(instance_member(field.type,
                                                declarations.child_occurrences.name[path.member]),
                                1);
                    initializers.push_back(field.initializer);
                }
                result.add(add_record({.name = name(view_name), .children = members.build()}), 2);
                FunctionDefinition const method{
                    .name = unpack,
                    .return_type = named_type(view_name),
                    .implementation = {.kind = FunctionImplementationKind::body,
                                       .body = {return_stmt(init_list(initializers))}},
                    .exception_specification = {.kind = FunctionExceptionKind::noexcept_},
                    .receiver =
                        read_only ? FunctionReceiver::const_lvalue : FunctionReceiver::lvalue,
                    .flags = FunctionDefinition::nodiscard_constexpr_header_definition};
                result.add(header_function(add_function(method)), 2);
            }
            // A const lvalue receiver alone also accepts temporaries.
            result.add(header_function(add_function(
                           {.name = unpack,
                            .return_type = std_types().void_,
                            .implementation = {.kind = FunctionImplementationKind::deleted},
                            .receiver = FunctionReceiver::const_rvalue})),
                       2);
        }
        return ioj::ok<Result>(result.build());
    }

  private:
    auto lower_field(schema::RecordFieldPath const& path,
                     CppTypeId self,
                     std::optional<schema::TypeId> packed_owner,
                     bool read_only) -> ErrorOr<GroupField> {
        using Result = ErrorOr<GroupField>;

        auto const& members{ctx_.declarations.child_occurrences};
        if (!packed_owner && path.storage.value == 0) {
            auto type{lower_member_type(ctx_, path.member)};
            auto const occurrence{ctx_.semantic.resolved(path.module, members.type[path.member])};
            auto const& uses{ctx_.semantic.occurrences()};
            auto const form{uses.physical_form[occurrence]};
            if (form == PhysicalTypeForm::lvalue_reference ||
                form == PhysicalTypeForm::rvalue_reference ||
                uses.physical_flags[occurrence].cv_qualified()) {
                type = template_type(
                    named_type("std::remove_reference_t",
                               NameOrigin::global,
                               {dependency("std::remove_reference_t", "type_traits")}),
                    {type});
            }
            return ioj::ok<Result>(GroupField{decorate_type(type, "", read_only ? " const&" : "&"),
                                              named(members.name[path.member])});
        }

        auto owner_type{self};
        auto object{unary(UnaryOperator::dereference, named("this"))};
        if (path.storage.value != 0) {
            auto const reference{members.type[path.storage]};
            auto const occurrence{ctx_.semantic.resolved(ctx_.module, reference)};
            packed_owner = ctx_.semantic.occurrences().type[occurrence];
            owner_type = ctx_.resolve(reference);
            object = named(members.name[path.storage]);
        }
        auto field_result{packed_group_field(ctx_, *packed_owner, path.member)};
        if (!field_result) {
            return ioj::err<Result>(field_result.error());
        }
        auto const field{(*field_result)};
        auto const proxy{template_type(
            named_type("ioj::PackedFieldRef",
                       NameOrigin::global,
                       {dependency("ioj::PackedFieldRef", "ioj/packed_value.h")}),
            {type_reference(read_only ? decorate_type(owner_type, "", " const") : owner_type),
             address_of(scope_name(owner_type, field.accessor)),
             address_of(scope_name(owner_type, "set_" + field.accessor))})};
        if (read_only && ctx_.text(ctx_.semantic.cpp_spelling(field.logical_type)) != "bool") {
            return ioj::ok<Result>(GroupField{nested_type(proxy, "value_type"),
                                              call(member_name(object, field.accessor))});
        }
        return ioj::ok<Result>(GroupField{proxy, init_list({object}, proxy)});
    }

    LoweringContext& ctx_;
};

}

auto lower_record_groups(LoweringContext& ctx,
                         DeclarationHandle record,
                         CppTypeId self,
                         std::optional<schema::TypeId> packed_owner) -> ErrorOr<Nodes> {
    return GroupLowering{ctx}.emit(record, self, packed_owner);
}

}
