#include "declaration_emission.h"
#include "lowering.h"
#include "lowering_context.h"
#include "record_reader_lowering.h"

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/nodes.h>
#include <lispb/path_utils.h>

#include <algorithm>
#include <span>
#include <string>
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
        NodeListBuilder static_checks;

        auto append_declarations = [&](NodeListBuilder& output, Nodes const& nodes) {
            if (nodes.empty()) {
                return;
            }

            if (auto const namespace_name{settings.namespace_name}; namespace_name != StringId{}) {
                output.add(namespace_node(namespace_name, nodes));
            } else {
                output.append(nodes);
            }
        };

        for (auto const& emission : emissions) {
            header.append(emission.header_prefix);
            header_declarations.append(emission.header);

            if (!emission.header_immediate_global.empty()) {
                append_declarations(header_sections, header_declarations.build());
                header_sections.append(emission.header_immediate_global);
            }

            header_global.append(emission.header_global);
            static_checks.append(emission.static_checks);
        }

        append_declarations(header_sections, header_declarations.build());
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

        if (auto const checks{static_checks.build()}; !checks.empty()) {
            auto const& module{ctx.output.headers[ctx.header.value]};
            NodeListBuilder companion;
            companion.add(include(module.include_path, IncludeStyle::quoted));
            companion.add(include_dependencies());
            append_declarations(companion, checks);

            auto const header_path{ctx.text(settings.header)};
            std::string path{header_path.as_view()};
            path.resize(path.size() - path_extension(path).size());
            path += ".generated_static_checks.h";
            std::ranges::replace(path, '\\', '/');
            files.push_back({.path = store_text(path), .nodes = companion.build()});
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
