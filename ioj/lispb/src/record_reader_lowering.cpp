#include "record_reader_lowering.h"

#include "lowering_context.h"
#include "lowering_utils.h"
#include "s7_exports.h"

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/standard_types.h>
#include <lispb/initializer.h>
#include <lispb/records.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {

namespace {

auto record_reader_header_path(std::string_view header) -> std::string {
    auto const path{std::filesystem::path{header}};
    return (path.parent_path() /
            std::format("{}_reader{}", path.stem().string(), path.extension().string()))
        .generic_string();
}

class RecordReaderLowering : public CppIRBuilder {
  public:
    explicit RecordReaderLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto lower(LoweringContext& ctx, S7Exports const& exports, NodeListBuilder& header)
        -> std::optional<CppFileDefinition> {
        auto const& module{ctx.output.headers[ctx.header.value]};
        NodeListBuilder readers;
        for (auto type : module.declarations) {
            if (auto row{exports.find(type)}) {
                lower_type(ctx, exports, *row, header, readers);
            }
        }

        auto nodes{readers.build()};
        if (nodes.empty()) {
            return std::nullopt;
        }
        NodeListBuilder reader;
        reader.add(include(module.include_path, IncludeStyle::quoted));
        reader.add(include_dependencies());
        for (auto dependency : reader_includes(ctx, exports)) {
            reader.add(include(dependency, IncludeStyle::quoted));
        }
        reader.add(namespace_node(store_text("ioj::s7"), nodes));
        auto const path{record_reader_header_path(ctx.text(module.file.header))};
        return CppFileDefinition{.path = store_text(path), .nodes = reader.build()};
    }

  private:
    void lower_type(LoweringContext& ctx,
                    S7Exports const& exports,
                    std::uint32_t row,
                    NodeListBuilder& header,
                    NodeListBuilder& readers) {
        auto const type{exports.types[row]};
        auto const& records{ctx.graph.records()};
        auto const& standard{ctx.ir.types.standard_types()};
        auto const value_type{named_type(ctx.spelling(type), NameOrigin::global)};
        auto const tag{ctx.graph.name(type)};
        NodeListBuilder schema;
        schema.add(constexpr_member(standard.string_view, store_text("tag"), string_literal(tag)));

        std::vector<Syntax> names;
        std::vector<CppTypeId> bases;
        if (type.kind() == TypeKind::EnumArray) {
            auto const index_type{ctx.graph.enum_arrays().index_type[type.enum_array().value()]};
            auto const index{ctx.output.lower_type(ctx.ir.types, index_type, ctx.header)};
            bases.push_back(template_type(named_type("ioj::s7::EnumArrayProjection",
                                                     NameOrigin::global,
                                                     {store_text("ioj/s7/record_projection.h")}),
                                          {index}));
            for (auto field : ctx.graph.enums().values(index_type)) {
                names.push_back(string_literal(ctx.graph.enums().spelling(field)));
            }
        } else {
            for (auto member : records.members(type)) {
                names.push_back(string_literal(records.member_name[member]));
            }
        }

        schema.add(array_member(standard, "field_names", standard.string_view, names));
        if (exports.flags[row].positional()) {
            schema.add(constexpr_member(standard.bool_, store_text("positional"), literal(true)));
        }

        auto const metadata{add_record({
            .name = template_id(name("RecordSchema"), {type_reference(value_type)}),
            .children = schema.build(),
            .bases = std::move(bases),
            .template_declaration = template_specialization(),
            .dependencies = {store_text("ioj/s7/record_schema.h")},
        })};

        auto const s7_namespace{store_text("ioj::s7")};
        auto const rules{exports.fields(row)};
        if (rules.empty()) {
            header.add(namespace_node(s7_namespace, {metadata}));
            return;
        }

        std::vector<Syntax> absent;
        NodeListBuilder checks;
        auto const start{records.member_ranges[type.record().value()].start()};
        for (auto i : rules) {
            auto const ordinal{exports.field_member[i] - start};
            if (exports.field_flags[i].allow_none()) {
                absent.push_back(literal(ordinal));
            }

            auto const constraints{constraint_arguments(ctx.ir, exports, i)};
            if (!constraints.empty()) {
                auto const condition{binary(BinaryOperator::Equal, named("I"), literal(ordinal))};
                auto const check{call(named("check"), constraints)};
                checks.add(if_stmt(condition, save_nodes({expr_stmt(check)}), true));
            }
        }

        NodeListBuilder declarations;
        if (!absent.empty()) {
            declarations.add(array_member(standard, "allows_none", standard.size_t, absent));
        }

        if (auto body{checks.build()}; !body.empty()) {
            declarations.add(field_checks(standard, std::move(body)));
        }

        auto const reader_name{template_id(name("TypeReader"), {type_reference(value_type)})};
        auto const forward{forward_declaration(reader_name, template_specialization())};
        header.add(namespace_node(s7_namespace, {metadata, forward}));

        auto const reader{add_record({
            .name = reader_name,
            .children = declarations.build(),
            .bases = {template_type(named_type("ioj::s7::RecordReader", NameOrigin::global),
                                    {value_type})},
            .template_declaration = template_specialization(),
        })};
        readers.add(reader);
    }

    auto constraint_arguments(CppIR& ir, S7Exports const& exports, std::uint32_t i)
        -> std::vector<Syntax> {
        auto const flags{exports.field_flags[i]};
        auto const minimum{exports.field_minimum[i]};
        auto const maximum{exports.field_maximum[i]};
        std::vector<Syntax> checks;
        auto reference = [&](std::string_view name) {
            return type_reference(named_type("ioj::s7::constraints::" + std::string{name},
                                             NameOrigin::global,
                                             {store_text("ioj/s7/field_constraints.h")}));
        };

        auto const constraint{[&](std::string_view check) { checks.push_back(reference(check)); }};

        if (flags.positive()) {
            constraint("positive");
        }

        if (flags.nonnegative()) {
            constraint("nonnegative");
        }

        if (flags.finite()) {
            constraint("finite");
        }

        if (minimum.kind != InitializerKind::absent) {
            checks.push_back(
                call(reference("minimum"), {lower_initializer(ir, exports.bounds, minimum)}));
        }

        if (maximum.kind != InitializerKind::absent) {
            checks.push_back(
                call(reference("maximum"), {lower_initializer(ir, exports.bounds, maximum)}));
        }

        return checks;
    }

    auto array_member(StandardTypes const& standard,
                      std::string_view name,
                      CppTypeId type,
                      std::span<Syntax const> values) -> NodeId {
        auto const array_type{template_type(
            standard.array, {type_reference(type), literal(static_cast<int>(values.size()))})};
        return constexpr_member(array_type, store_text(name), init_list(values));
    }

    auto field_checks(StandardTypes const& standard, Nodes body) -> NodeId {
        return add_function({
            .name = name("checks"),
            .return_type = standard.void_,
            .parameters = {parameter("auto&&", "check")},
            .implementation = {.kind = FunctionImplementationKind::body, .body = std::move(body)},
            .receiver = FunctionReceiver::static_,
            .template_declaration =
                template_declaration({value_template_parameter(standard.size_t, store_text("I"))}),
        });
    }

    auto reader_includes(LoweringContext const& ctx, S7Exports const& exports)
        -> std::vector<StringId> {
        auto const& records{ctx.graph.records()};
        std::vector<StringId> includes{store_text("ioj/s7/record_reader.h")};
        auto add = [&](StringId header) {
            if (!std::ranges::contains(includes, header)) {
                includes.push_back(header);
            }
        };

        std::vector<TypeId> seen;
        auto visit = [&](auto&& self, TypeId type) -> void {
            if (type.kind() != TypeKind::Record || std::ranges::contains(seen, type)) {
                return;
            }
            auto const row{exports.find(type)};
            if (!row) {
                return;
            }
            seen.push_back(type);

            auto const provider{ctx.output.owner(type)};
            if (provider != ctx.header && !exports.fields(*row).empty()) {
                add(store_text(record_reader_header_path(
                    ctx.text(ctx.output.headers[provider.value].include_path))));
                return;
            }

            for (auto const header : exports.reader_includes[*row]) {
                add(header);
            }

            for (auto const member : records.members(type)) {
                self(self, records.member_type[member]);
            }
        };

        for (auto const type : ctx.output.headers[ctx.header.value].declarations) {
            visit(visit, type);
        }
        return includes;
    }
};

} // namespace

auto lower_s7(LoweringContext& ctx, S7Exports const& exports, NodeListBuilder& header)
    -> std::optional<CppFileDefinition> {
    return RecordReaderLowering{ctx.ir}.lower(ctx, exports, header);
}

} // namespace lispb::cpp::detail
