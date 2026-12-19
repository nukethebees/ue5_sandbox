#include <lispb/generator.h>

#include "cpp_export.h"
#include "declaration_emission.h"
#include "format_generated.h"
#include "lowering.h"
#include "lowering_context.h"
#include "s7_export.h"

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/path_utils.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/strings.h>
#include <lispb/text_artifact.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp {
namespace {

class ModuleLowering : public CppIRBuilder {
  public:
    explicit ModuleLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    /* **************************************** */
    // Module emission
    /* **************************************** */
    auto enum_array(detail::LoweringContext& ctx, TypeId array) -> detail::DeclarationEmission {
        auto const& arrays{ctx.graph.enum_arrays};
        auto const row{array.index()};
        auto const index{ctx.resolve(arrays.index_type[row])};
        auto const value{ctx.resolve(arrays.value_type[row])};
        auto const alias{template_type(
            named_type("ioj::EnumArray", NameOrigin::global, {store_text("ioj/enum_array.h")}),
            {value, index})};
        return {.header = {using_declaration(ctx.graph.name(array), alias)}};
    }

    auto generated_forward_declarations(HeaderId header,
                                        TypeGraph const& graph,
                                        CppExport const& output) -> detail::DeclarationEmission {
        NodeListBuilder decls;

        for (auto node : output.headers[header.value].forwards) {
            decls.add(forward_declaration(name(graph.name(node))));
        }

        return {.header = decls.build()};
    }
};

} // namespace

auto ModuleLowerer::lower_modules(CppExport output, S7Exports const& exports)
    -> ErrorOr<std::vector<CppFileDefinition>> {
    using Result = ErrorOr<std::vector<CppFileDefinition>>;
    for (auto const type : exports.types) {
        if (output.owner(graph, type) == HeaderId{}) {
            return err<Result>(diagnostics.add<DiagnosticKind::missing_cpp_owner>(
                {}, diagnostics.strings().view(graph.name(type)), "S7 export"));
        }
    }

    ModuleLowering emitter{ir};
    std::vector<CppFileDefinition> result;
    detail::LoweringContext ctx{ir, diagnostics, graph, semantic, {}, std::move(output)};
    auto const header_count{ctx.output.headers.size()};
    for (std::uint32_t row{}; row < header_count; ++row) {
        ctx.header = HeaderId{row};
        auto const& header{ctx.output.headers[row]};
        auto const& decls{header.order};
        std::vector<detail::DeclarationEmission> emissions;
        emissions.reserve(decls.size() + 1);
        emissions.push_back(emitter.generated_forward_declarations(ctx.header, graph, ctx.output));

        for (auto value : decls) {
            switch (value.kind()) {
                case LanguageKeyword::integer_scalar:
                case LanguageKeyword::tagged_union:
                    emissions.push_back(detail::lower_packed_value(ctx, value));
                    break;
                case LanguageKeyword::record: {
                    if (!graph.records.packed[value.index()]) {
                        emissions.push_back(detail::lower_record(ctx, value));
                        break;
                    }

                    emissions.push_back(detail::lower_packed_value(ctx, value));
                    break;
                }
                case LanguageKeyword::table:
                    emissions.push_back(detail::lower_soa_declaration(ctx, value));
                    break;
                case LanguageKeyword::enum_array:
                    emissions.push_back(emitter.enum_array(ctx, value));
                    break;
                case LanguageKeyword::enum_: {
                    auto emission{detail::lower_enum(ctx, value)};
                    RETURN_IF_ERROR(emission);
                    emissions.push_back(std::move(*emission));
                    break;
                }
                default:
                    std::unreachable();
            }
        }

        for (auto& file : detail::assemble_module(ctx, header.file, emissions, exports)) {
            result.push_back(std::move(file));
        }
    }

    return ok<Result>(std::move(result));
}

auto ModuleRenderer::render_files(std::span<CppFileDefinition const> files)
    -> ErrorOr<std::vector<TextArtifact>> {
    using Result = ErrorOr<std::vector<TextArtifact>>;

    std::vector<TextArtifact> result;
    std::set<std::string> paths;
    result.reserve(files.size());
    CppRenderer renderer{ir, diagnostics};

    for (auto const& file : files) {
        auto path{std::filesystem::path{ir.strings.view(file.path)}.lexically_normal()};
        if (!paths.insert(output_path_key(path)).second) {
            return err<Result>(diagnostics.add<DiagnosticKind::duplicate_generated_output_path>(
                {}, path.string()));
        }

        auto render_result{renderer.render(file)};
        RETURN_IF_ERROR(render_result);
        result.push_back({std::move(path), std::move(*render_result)});
    }

    return ok<Result>(std::move(result));
}

auto FileFormatter::format_files(std::span<TextArtifact> files) -> DiagnosticId {
    using Result = DiagnosticId;

    auto formatted_result{detail::format_generated(diagnostics, files, project_root)};
    RETURN_IF_ERROR(formatted_result);
    auto formatted{std::move(*formatted_result)};
    auto const count{files.size()};

    for (std::size_t index{}; index < count; ++index) {
        files[index].content = std::move(formatted[index]);
    }

    return {};
}

} // namespace lispb::cpp
