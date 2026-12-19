#include "enum_array_lowering.h"

#include "declaration_emission.h"
#include "lowering_context.h"

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <cassert>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace lispb::cpp::detail {

namespace {

class EnumArrayLowering : public CppIRBuilder {
  public:
    explicit EnumArrayLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto lower(LoweringContext& ctx, TypeId array) -> DeclarationEmission {
        auto const& arrays{ctx.graph.enum_arrays};
        assert(array.kind() == LanguageKeyword::enum_array);
        auto const row{array.index()};
        auto const index{ctx.resolve(arrays.index_type[row])};
        auto const value{ctx.resolve(arrays.value_type[row])};
        auto const alias{template_type(
            named_type("ioj::EnumArray", NameOrigin::global, {store_text("ioj/enum_array.h")}),
            {value, index})};
        DeclarationEmission emission{.header = {using_declaration(ctx.graph.name(array), alias)}};
        auto const& s7{arrays.s7_projection[row]};
        if (!s7) {
            return emission;
        }

        auto const array_type{named_type(ctx.spelling(array), NameOrigin::global)};
        auto const projection{template_type(named_type("ioj::s7::EnumArrayProjection",
                                                       NameOrigin::global,
                                                       {store_text("ioj/s7/record_projection.h")}),
                                            {index})};

        std::vector<Syntax> names;

        for (auto field : ctx.graph.enums.values(arrays.index_type.type(row))) {
            names.push_back(string_literal(ctx.graph.enums.spelling(field)));
        }

        NodeListBuilder schema;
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
            .dependencies = {store_text("ioj/s7/record_schema.h")},
        })};
        emission.header_global.push_back(namespace_node(store_text("ioj::s7"), {metadata}));

        return emission;
    }
};

}

auto lower_enum_array(LoweringContext& ctx, TypeId array) -> DeclarationEmission {
    return EnumArrayLowering{ctx.ir}.lower(ctx, array);
}

}
