#include "enum_array_lowering.h"

#include "declaration_emission.h"
#include "lowering_context.h"
#include <ioj/expected.h>

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/diagnostics.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <format>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace lispb::cpp::detail {

auto enum_array_field_names(Diagnostics& diagnostics,
                            schema::TypeGraph const& graph,
                            schema::TypeId type) -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    auto const& definitions{graph.definitions()};
    auto const index{definitions.enum_arrays.index_type[graph.definition(type)]};
    auto const enumeration{graph.definition(graph.occurrences().type[index])};
    auto const values{graph.enum_domains().values(definitions.enums.domain[enumeration])};
    auto const& enumerators{graph.declarations().enumerators};
    std::vector<StringId> names;
    names.reserve(values.size());
    std::set<StringId> seen;
    for (auto const value : values) {
        auto const name{enumerators.serialized_name[value].value_or(enumerators.name[value])};
        auto const key{graph.strings().view(name)};
        if (key.empty() ||
            key.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.?!") !=
                std::string_view::npos) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::invalid_s7_field_name>({}, key));
        }
        if (!seen.insert(name).second) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::duplicate_s7_field_name>({}, key));
        }
        names.push_back(name);
    }
    return ioj::ok<Result>(std::move(names));
}

namespace {

class EnumArrayLowering : public CppIRBuilder {
  public:
    explicit EnumArrayLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto lower(LoweringContext& ctx, DeclarationHandle array) -> ErrorOr<DeclarationEmission> {
        using Result = ErrorOr<DeclarationEmission>;

        auto const& arrays{ctx.declarations.enum_arrays};
        if (!arrays.cpp_projection[array]) {
            return ioj::ok<Result>(DeclarationEmission{});
        }

        auto const index{ctx.resolve(arrays.index_type[array])};
        auto const value{ctx.resolve(arrays.value_type[array])};
        auto const alias{
            template_type(named_type("ioj::EnumArray",
                                     NameOrigin::global,
                                     {dependency("ioj::EnumArray", "ioj/enum_array.h")}),
                          {value, index})};
        DeclarationEmission emission{.header = {using_declaration(arrays.name[array], alias)}};
        auto const& s7{arrays.s7_projection[array]};
        if (!s7) {
            return ioj::ok<Result>(std::move(emission));
        }

        auto const type{ctx.semantic.find_declared(ctx.module, arrays.name[array]).value()};
        auto const array_type{
            named_type(ctx.text(ctx.semantic.cpp_spelling(type)), NameOrigin::global)};
        auto const projection{template_type(
            named_type("ioj::s7::EnumArrayProjection",
                       NameOrigin::global,
                       {dependency("ioj::s7::EnumArrayProjection", "ioj/s7/record_projection.h")}),
            {index})};

        std::vector<Syntax> names;
        auto enum_array_field_names_result{
            enum_array_field_names(ctx.diagnostics, ctx.semantic, type)};
        if (!enum_array_field_names_result) {
            return ioj::err<Result>(enum_array_field_names_result.error());
        }
        for (auto const field : std::move(*enum_array_field_names_result)) {
            names.push_back(string_literal(field));
        }

        auto schema{node_list()};
        schema.add(
            constexpr_member(std_types().string_view, store_text("tag"), string_literal(s7->tag)));
        auto const fields{
            template_type(std_types().array,
                          {std_types().string_view, intern_type(std::to_string(names.size()))})};
        schema.add(constexpr_member(fields, store_text("field_names"), init_list(names)));
        auto const metadata{add_record({
            .name = template_id(name("RecordSchema"), {type_reference(array_type)}),
            .children = schema.build(),
            .bases = {projection},
            .template_declaration = template_specialization(),
            .dependencies = {dependency("ioj::s7::RecordSchema", "ioj/s7/record_schema.h")},
        })};
        emission.header_global.push_back(namespace_node(store_text("ioj::s7"), {metadata}));
        return ioj::ok<Result>(std::move(emission));
    }
};

}

auto lower_enum_array(LoweringContext& ctx, DeclarationHandle array)
    -> ErrorOr<DeclarationEmission> {
    return EnumArrayLowering{ctx.ir}.lower(ctx, array);
}

}
