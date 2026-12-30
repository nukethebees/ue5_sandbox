#include "record_reader_lowering.h"

#include "lowering_context.h"
#include "s7_exports.h"
#include <ioj/frame_array.h>
#include <ioj/linear_set.h>

#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/standard_types.h>
#include <lispb/indices.h>
#include <lispb/path_utils.h>
#include <lispb/records.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {

namespace {

auto record_reader_header_path(std::string_view header) noexcept -> std::string {
    std::string path{header};
    path.insert(header.size() - path_extension(header).size(), "_reader");
    std::ranges::replace(path, '\\', '/');
    return path;
}

auto needs_reader_header(S7Exports const& exports, std::uint32_t row) -> bool {
    return !exports.allows_none[row].empty() || !exports.reader_includes[row].empty();
}

class RecordReaderLowering : public CppIRBuilder {
  public:
    explicit RecordReaderLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto lower(LoweringContext& ctx, S7Exports const& exports, NodeListBuilder& header)
        -> std::optional<CppFileDefinition> {
        auto const& module{ctx.output.headers[ctx.header.value]};
        NodeListBuilder readers;
        bool emit_reader{};
        for (auto type : module.declarations) {
            if (auto row{exports.find(type)}) {
                lower_type(ctx, exports, *row, header, readers);
                emit_reader = emit_reader || needs_reader_header(exports, *row);
            }
        }

        if (!emit_reader) {
            return std::nullopt;
        }

        NodeListBuilder reader;
        reader.add(include(module.include_path, IncludeStyle::quoted));
        reader.add(include_dependencies());
        for (auto dependency : reader_includes(ctx, exports)) {
            reader.add(include(dependency, IncludeStyle::quoted));
        }

        if (auto nodes{readers.build()}; !nodes.empty()) {
            reader.add(namespace_node("ioj::s7", nodes));
        }

        auto const header_path{ctx.text(module.file.header)};
        auto const path{record_reader_header_path(header_path.as_view())};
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
        auto const spelling{ctx.spelling(type)};
        auto const value_type{named_type(spelling.as_view(), NameOrigin::global)};
        auto const tag{ctx.graph.name(type)};
        NodeListBuilder schema;
        schema.add(constexpr_member(standard.string_view, "tag", string_literal(tag)));

        ioj::FrameArray<Syntax> names;
        std::vector<CppTypeId> bases;
        if (type.kind() == TypeKind::EnumArray) {
            auto const index_type{ctx.graph.enum_arrays().index_type[type.enum_array().value()]};
            auto const index{ctx.output.lower_type(ctx.ir.types, index_type, ctx.header)};
            bases.push_back(template_type(named_type("ioj::s7::EnumArrayProjection",
                                                     NameOrigin::global,
                                                     {"ioj/s7/record_projection.h"}),
                                          {index}));
            for (auto field : ctx.graph.enums().values(index_type)) {
                names.push_back(string_literal(ctx.graph.enums().spelling(field)));
            }
        } else {
            for (auto member : records.members(type)) {
                names.push_back(string_literal(records.member_name[member]));
            }
        }

        schema.add(array_member(standard, "field_names", standard.string_view, names.view()));
        if (exports.flags[row].positional()) {
            schema.add(constexpr_member(standard.bool_, "positional", literal(true)));
        }

        auto const metadata{add_record({
            .name = template_id(name("RecordSchema"), {type_reference(value_type)}),
            .children = schema.build(),
            .bases = std::move(bases),
            .dependencies = {store_text("ioj/s7/record_schema.h")},
        })};

        auto const ordinals{exports.allows_none[row]};
        if (ordinals.empty()) {
            header.add(namespace_node("ioj::s7", {metadata}));
            return;
        }

        ioj::FrameArray<Syntax> absent;
        for (auto ordinal : ordinals) {
            absent.push_back(literal(ordinal));
        }

        auto const reader_name{template_id(name("TypeReader"), {type_reference(value_type)})};
        auto const forward{forward_declaration(reader_name)};
        header.add(namespace_node("ioj::s7", {metadata, forward}));

        auto const reader{add_record({
            .name = reader_name,
            .children = {array_member(standard, "allows_none", standard.size_t, absent.view())},
            .bases = {template_type(named_type("ioj::s7::RecordReader", NameOrigin::global),
                                    {value_type})},
        })};
        readers.add(reader);
    }

    auto array_member(StandardTypes const& standard,
                      std::string_view name,
                      CppTypeId type,
                      std::span<Syntax const> values) -> NodeId {
        auto const array_type{template_type(
            standard.array, {type_reference(type), literal(static_cast<int>(values.size()))})};
        return constexpr_member(array_type, name, init_list(values));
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

        ioj::LinearSet<TypeId> seen;
        // A record can be revisited after every exported type has been seen.
        seen.reserve(exports.types.size() + 1);

        auto visit = [&](auto&& self, TypeId type) -> void {
            if (type.kind() != TypeKind::Record) {
                return;
            }

            auto const row{exports.find(type)};
            if (!row || !seen.insert(type)) {
                return;
            }

            auto const provider{ctx.output.owner(type)};
            if (provider != ctx.header && needs_reader_header(exports, *row)) {
                auto const path{ctx.text(ctx.output.headers[provider.value].include_path)};
                add(store_text(record_reader_header_path(path.as_view())));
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
