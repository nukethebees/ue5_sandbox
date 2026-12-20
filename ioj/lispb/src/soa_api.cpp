#include "soa_api.h"

#include "lowering_context.h"
#include "soa_receiver.h"

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/declaration_names.h>
#include <lispb/indices.h>
#include <lispb/soas.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <string>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class SoaApiLowering : public CppIRBuilder {
  public:
    explicit SoaApiLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    /* **************************************** */
    // Lowering
    /* **************************************** */
    auto soa_row_operations(SoaReceiver receiver, std::string const& type_name, CppTypeId base)
        -> CppTypeId {
        if (receiver == SoaReceiver::const_view) {
            return base;
        }

        auto const operations{receiver == SoaReceiver::owner ? "OwnerRowOperations"
                                                             : "ViewRowOperations"};
        return template_type(named_type("ioj::soa_storage_detail::" + std::string{operations},
                                        NameOrigin::global,
                                        {store_text(receiver == SoaReceiver::owner
                                                        ? "ioj/single_allocation/operations.h"
                                                        : "ioj/single_allocation/view.h")}),
                             {named_type(type_name), base});
    }

    auto schema_rows(LoweringContext& ctx, TypeId schema) -> Nodes {
        auto const& soas{ctx.graph.soas};
        NodeListBuilder result;

        if (auto const equivalent{soas.equivalent_type[schema.index()]};
            equivalent.type.is_valid()) {
            result.add(using_declaration(store_text("equivalent_type"), ctx.resolve(equivalent)));
            std::vector<Syntax> args;

            for (auto member : soas.members(schema)) {
                auto const name{snake_case(ctx.text(soas.column_name[member]))};
                args.push_back(subscript(member_call(named("columns"), name), named("index")));
            }

            auto const value{init_list(args, named_type("equivalent_type"))};
            FunctionDefinition const function{
                .name = this->name("operator[]"),
                .return_type = named_type("equivalent_type"),
                .parameters = {parameter("this auto const&", "self"),
                               parameter(std_types().u32, "index")},
                .implementation = {.kind = FunctionImplementationKind::body,
                                   .body = {assertion(binary(BinaryOperator::Less,
                                                             named("index"),
                                                             member_call(named("self"), "num"))),
                                            variable("auto const&",
                                                     "columns",
                                                     member_call(named("self"), "view")),
                                            return_stmt(value)}},
            };
            result.add(add_function(function));
        }

        auto writable = [&](auto&& self, TypeId table) -> bool {
            if (!soas.equivalent_type.type(table.index()).is_valid()) {
                return false;
            }

            for (auto member : soas.members(table)) {
                if (!soas.column_equivalent_member[member].value) {
                    return false;
                }

                if (auto const child{soas.nested(member)}; child.is_valid() && !self(self, child)) {
                    return false;
                }
            }

            return true;
        };

        if (writable(writable, schema)) {
            result.add(using_declaration(store_text("writable_equivalent"),
                                         named_type("equivalent_type")));
            std::vector<Syntax> values;

            auto expand = [&](auto&& self, TypeId table, auto receiver) -> void {
                for (auto member : soas.members(table)) {
                    auto value{member_access(
                        receiver, snake_case(ctx.text(soas.column_equivalent_member[member])))};
                    if (soas.column_equivalent_accessor[member]) {
                        value = call(value);
                    }

                    if (auto const child{soas.nested(member)}; child.is_valid()) {
                        self(self, child, value);
                    } else {
                        values.push_back(value);
                    }
                }
            };
            expand(expand, schema, named("value"));

            FunctionDefinition const function{
                .name = this->name("equivalent_values"),
                .return_type = intern_type("decltype(auto)"),
                .parameters = {parameter(
                                   decorate_type(named_type("equivalent_type"), "", " const&"),
                                   "value"),
                               parameter("auto&&", "func")},
                .implementation = {.kind = FunctionImplementationKind::body,
                                   .body = {return_stmt(call(this->name("func"), values))}},
                .receiver = FunctionReceiver::static_,
            };
            result.add(add_function(function));
        }

        return result.build();
    }
};

} // namespace

auto schema_rows(LoweringContext& ctx, TypeId schema) -> Nodes {
    return SoaApiLowering{ctx.ir}.schema_rows(ctx, schema);
}

auto soa_row_operations(LoweringContext& ctx,
                        SoaReceiver receiver,
                        std::string const& type_name,
                        CppTypeId base) -> CppTypeId {
    return SoaApiLowering{ctx.ir}.soa_row_operations(receiver, type_name, base);
}

} // namespace lispb::cpp::detail
