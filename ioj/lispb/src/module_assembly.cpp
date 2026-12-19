#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"
#include "record_reader_lowering.h"

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/node_list_builder.h>

#include <span>
#include <utility>
#include <vector>

namespace lispb::cpp::detail {
namespace {

class ModuleAssembler : public CppIRBuilder {
  public:
    explicit ModuleAssembler(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto assemble_module(LoweringContext& ctx,
                         FileOptions const& settings,
                         std::span<DeclarationEmission> emissions,
                         S7Exports const& exports) -> std::vector<CppFileDefinition> {
        NodeListBuilder header;
        header.add(include_dependencies());

        if (!settings.prelude_lines.empty()) {
            header.add(raw_lines(settings.prelude_lines));
        }

        NodeListBuilder header_declarations;
        NodeListBuilder header_sections;
        NodeListBuilder header_global;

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
        auto reader{lower_s7(ctx, exports, header)};

        if (!settings.epilogue_lines.empty()) {
            header.add(raw_lines(settings.epilogue_lines));
        }

        std::vector<CppFileDefinition> files;
        files.push_back({.path = settings.header, .nodes = header.build()});

        if (reader) {
            files.push_back(std::move(*reader));
        }
        return files;
    }
};

} // namespace

auto assemble_module(LoweringContext& ctx,
                     FileOptions const& settings,
                     std::span<DeclarationEmission> emissions,
                     S7Exports const& exports) -> std::vector<CppFileDefinition> {
    return ModuleAssembler{ctx.ir}.assemble_module(ctx, settings, emissions, exports);
}

} // namespace lispb::cpp::detail
