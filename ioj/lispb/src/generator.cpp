#include <lispb/generator.h>

#include "cpp_export.h"
#include "declaration_emission.h"
#include "enum_array_lowering.h"
#include "format_generated.h"
#include "lowering.h"
#include "lowering_context.h"

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/path_utils.h>
#include <lispb/record_fields.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>
#include <lispb/text_artifact.h>
#include <lispb/type_graph.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <map>
#include <set>
#include <span>
#include <string>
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

auto scheme_expression(Strings const& strings,
                       InitializerValues const& payloads,
                       SchemaInitializer value) -> std::string {
    switch (value.kind) {
        case InitializerKind::absent:
        case InitializerKind::type_default:
            std::unreachable();
        case InitializerKind::target:
            return std::string{strings.view(payloads.texts[value.index])};
        case InitializerKind::integer:
            return lispb::to_string(payloads.integers[value.index]);
        case InitializerKind::float32:
            return std::format("{:.17e}",
                               static_cast<double>(payloads.float32_values[value.index]));
        case InitializerKind::float64:
            return std::format("{:.17e}", payloads.float64_values[value.index]);
        case InitializerKind::boolean:
            return value.index != 0 ? "#t" : "#f";
        case InitializerKind::string: {
            std::string expression{"\""};
            for (auto const c : strings.view(payloads.texts[value.index])) {
                if (c == '"' || c == '\\') {
                    expression += '\\';
                }

                expression += c;
            }

            expression += '"';
            return expression;
        }
    }

    std::unreachable();
}

} // namespace

auto scheme_constructors(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         SemanticModel const& semantic) -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    auto const projection_of{[&](TypeId id) -> auto const& {
        auto const row{id.index()};
        return id.kind() == LanguageKeyword::enum_array ? graph.enum_arrays.s7_projection[row]
                                                        : graph.records.s7_projection[row];
    }};
    auto const text{[&](StringId id) { return std::string{diagnostics.strings().view(id)}; }};
    std::map<std::string, TypeId> tags;
    std::set<std::string> functions{"ioj-constructor",
                                    "ioj-logic-record",
                                    "copy-with",
                                    "record-ref",
                                    "record-set!",
                                    "deep-copy",
                                    "import",
                                    "export"};

    for (auto const type : graph.types()) {

        if ((type.kind() != LanguageKeyword::record &&
             type.kind() != LanguageKeyword::enum_array) ||
            !projection_of(type)) {
            continue;
        }

        auto const& projection{*projection_of(type)};
        auto const tag{text(projection.tag)};
        if (tag.empty() ||
            tag.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_?!") !=
                std::string::npos ||
            (tag.front() >= '0' && tag.front() <= '9')) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::invalid_s7_constructor_tag>({}, tag));
        }

        if (!tags.emplace(tag, type).second) {
            return err<Result>(diagnostics.add<DiagnosticKind::duplicate_s7_record_tag>({}, tag));
        }

        if (projection.constructor) {
            if (!functions.insert(tag).second) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::duplicate_s7_record_function>({}, tag));
            }
        }
    }

    std::string exports;
    std::string source;

    for (auto const& [tag, type] : tags) {
        std::string fields;
        std::string defaults;
        bool has_defaults{};
        auto const& projection{*projection_of(type)};

        if (type.kind() == LanguageKeyword::enum_array) {
            for (auto value : graph.enums.values(graph.enum_arrays.index_type.type(type.index()))) {
                auto const name{graph.enums.spelling(value)};
                std::format_to(
                    std::back_inserter(fields), "{}:{}", fields.empty() ? "" : " ", text(name));
            }
        } else {
            auto const& records{graph.records};
            for (auto const member : records.members(type)) {
                for (auto const field : records.fields(member)) {
                    if (records.member_s7[field].flags.exclude()) {
                        continue;
                    }

                    auto const name{records.member_name[field]};
                    auto const key{scheme_field_name(diagnostics.strings(), name)};
                    std::format_to(
                        std::back_inserter(fields), "{}:{}", fields.empty() ? "" : " ", key);

                    auto const value{scheme_default(graph, field)};
                    if (required_field(projection, name, value)) {
                        defaults += " #f";
                        continue;
                    }

                    has_defaults = true;
                    auto const expression{
                        scheme_expression(diagnostics.strings(), semantic.initializers, value)};
                    std::format_to(std::back_inserter(defaults), " (lambda () {})", expression);
                }
            }
        }

        auto const constructor{
            std::format("(ioj-constructor :{} #({}) {}{})",
                        tag,
                        fields,
                        projection.positional ? "#t" : "#f",
                        has_defaults ? std::format(" (vector{})", defaults) : "")};
        if (projection.constructor) {
            exports += " " + tag;
            source += std::format("(define {} {})\n", tag, constructor);
        } else {
            source += constructor + "\n";
        }
    }

    return ok<Result>(";; Generated by LispB. Do not edit.\n"
                      "(import \"Libraries/records.scm\" ioj-constructor ioj-logic-record)\n\n"
                      "(export" +
                      exports + ")\n\n" + source);
}

auto ModuleLowerer::lower_modules(CppExport output) -> ErrorOr<std::vector<CppFileDefinition>> {
    using Result = ErrorOr<std::vector<CppFileDefinition>>;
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
                    emissions.push_back(detail::lower_enum_array(ctx, value));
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

        for (auto& file : detail::assemble_module(ctx, header.file, emissions)) {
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
