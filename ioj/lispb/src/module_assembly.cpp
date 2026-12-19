#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"
#include "record_reader_lowering.h"

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_files.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/nodes.h>
#include <lispb/indices.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <span>
#include <string>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class ModuleAssembler : public CppIRBuilder {
  public:
    explicit ModuleAssembler(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto assemble_module(LoweringContext& ctx,
                         FileOptions const& settings,
                         std::span<DeclarationEmission> emissions) -> std::vector<CppFileId> {
        NodeListBuilder header;
        header.add(include_dependencies());

        if (!settings.prelude_lines.empty()) {
            header.add(raw_lines(settings.prelude_lines));
        }

        NodeListBuilder header_declarations;
        NodeListBuilder header_sections;
        NodeListBuilder header_global;
        NodeListBuilder reader_declarations;
        std::vector<StringId> reader_includes{store_text("ioj/s7/record_reader.h")};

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

            for (auto const include_value : emission.reader_includes) {
                if (std::ranges::find(reader_includes, include_value) == reader_includes.end()) {
                    reader_includes.push_back(include_value);
                }
            }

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

        std::vector<CppFileId> files{add_file({.path = settings.header, .nodes = header.build()})};

        auto reader_nodes{reader_declarations.build()};
        if (!reader_nodes.empty()) {
            NodeListBuilder reader;
            reader.add(include(ctx.output.headers[ctx.header].include_path, IncludeStyle::quoted));
            reader.add(include_dependencies());

            for (auto const include_value : reader_includes) {
                reader.add(include(include_value, IncludeStyle::quoted));
            }

            reader.add(namespace_node(store_text("ioj::s7"), reader_nodes));
            auto const reader_path{record_reader_header_path(ctx.text(settings.header))};
            files.push_back(add_file({.path = store_text(reader_path), .nodes = reader.build()}));
        }

        return files;
    }
};

} // namespace

auto assemble_module(LoweringContext& ctx,
                     FileOptions const& settings,
                     std::span<DeclarationEmission> emissions) -> std::vector<CppFileId> {
    return ModuleAssembler{ctx.ir}.assemble_module(ctx, settings, emissions);
}

} // namespace lispb::cpp::detail
