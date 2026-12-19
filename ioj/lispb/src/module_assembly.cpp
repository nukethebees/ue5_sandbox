#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/nodes.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/record_fields.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp::detail {
namespace {

auto record_reader_header_path(std::string_view header) -> std::string {
    auto const path{std::filesystem::path{header}};
    return (path.parent_path() /
            std::format("{}_reader{}", path.stem().string(), path.extension().string()))
        .generic_string();
}

auto generates_reader(LoweringContext const& ctx, HeaderId header) -> bool {
    auto const& records{ctx.graph.records};
    for (auto const type : ctx.output.headers[header.value].order) {
        if (type.kind() != LanguageKeyword::record || !records.s7_projection[type.index()]) {
            continue;
        }

        for (auto const member : records.members(type)) {
            if (needs_construction(records, member)) {
                return true;
            }

            for (auto const field : records.fields(member)) {
                auto const& options{records.member_s7[field]};
                if (!options.flags.exclude() &&
                    (options.needs_check() ||
                     allows_none(ctx.ir.strings, ctx.semantic, scheme_default(ctx.graph, field)))) {
                    return true;
                }
            }
        }
    }

    return false;
}

class ModuleAssembler : public CppIRBuilder {
  public:
    explicit ModuleAssembler(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto assemble_module(LoweringContext& ctx,
                         FileOptions const& settings,
                         std::span<DeclarationEmission> emissions)
        -> std::vector<CppFileDefinition> {
        NodeListBuilder header;
        header.add(include_dependencies());

        if (!settings.prelude_lines.empty()) {
            header.add(raw_lines(settings.prelude_lines));
        }

        NodeListBuilder header_declarations;
        NodeListBuilder header_sections;
        NodeListBuilder header_global;
        NodeListBuilder reader_declarations;

        auto flush_header_declarations = [&] {
            auto nodes{header_declarations.build()};
            if (nodes.empty()) {
                return;
            }

            if (auto const namespace_name{settings.namespace_name}; namespace_name.value) {
                header_sections.add(namespace_node(namespace_name, nodes));
            } else {
                header_sections.append(nodes);
            }
        };

        for (auto const& emission : emissions) {
            reader_declarations.append(emission.reader_declarations);

            header.append(emission.header_prefix);
            header_declarations.append(emission.header);

            if (!emission.header_immediate_global.empty()) {
                flush_header_declarations();
                header_sections.append(emission.header_immediate_global);
            }

            header_global.append(emission.header_global);
        }

        flush_header_declarations();
        header.append(header_sections.build());
        header.append(header_global.build());

        if (!settings.epilogue_lines.empty()) {
            header.add(raw_lines(settings.epilogue_lines));
        }

        std::vector<CppFileDefinition> files;
        files.push_back({.path = settings.header, .nodes = header.build()});

        auto reader_nodes{reader_declarations.build()};
        if (!reader_nodes.empty()) {
            NodeListBuilder reader;
            reader.add(
                include(ctx.output.headers[ctx.header.value].include_path, IncludeStyle::quoted));
            reader.add(include_dependencies());

            for (auto const include_value : reader_includes(ctx)) {
                reader.add(include(include_value, IncludeStyle::quoted));
            }

            reader.add(namespace_node(store_text("ioj::s7"), reader_nodes));
            auto const reader_path{record_reader_header_path(ctx.text(settings.header))};
            files.push_back({.path = store_text(reader_path), .nodes = reader.build()});
        }

        return files;
    }

  private:
    auto reader_includes(LoweringContext const& ctx) -> std::vector<StringId> {
        auto const& records{ctx.graph.records};
        std::vector<StringId> includes{store_text("ioj/s7/record_reader.h")};
        auto add = [&](StringId header) {
            if (!std::ranges::contains(includes, header)) {
                includes.push_back(header);
            }
        };

        std::set<TypeId> seen;
        auto visit = [&](auto&& self, TypeId type) -> void {
            auto const row{type.index()};
            if (type.kind() != LanguageKeyword::record || !records.s7_projection[row] ||
                !seen.insert(type).second) {
                return;
            }

            auto const provider{ctx.output.owner(ctx.graph, type)};
            if (provider != HeaderId{} && provider != ctx.header &&
                generates_reader(ctx, provider)) {
                add(store_text(record_reader_header_path(
                    ctx.text(ctx.output.headers[provider.value].include_path))));
                return;
            }

            for (auto const header : records.s7_projection[row]->reader_includes) {
                add(header);
            }

            for (auto const member : records.members(type)) {
                for (auto const field : records.fields(member)) {
                    self(self, records.member_type.type(field));
                }
            }
        };

        for (auto const type : ctx.output.headers[ctx.header.value].order) {
            visit(visit, type);
        }
        return includes;
    }
};

} // namespace

auto assemble_module(LoweringContext& ctx,
                     FileOptions const& settings,
                     std::span<DeclarationEmission> emissions) -> std::vector<CppFileDefinition> {
    return ModuleAssembler{ctx.ir}.assemble_module(ctx, settings, emissions);
}

} // namespace lispb::cpp::detail
