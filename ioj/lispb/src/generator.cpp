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

#include <algorithm>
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
        case InitializerKind::target:
            std::unreachable();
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
            return std::format("(deep-copy {})", expression);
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
                                    "ioj-register-record",
                                    "ioj-logic-record",
                                    "vector",
                                    "vector-ref",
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

    auto const& records{graph.records};
    auto const field_key{[&](std::uint32_t member) {
        return scheme_field_name(diagnostics.strings(), records.member_name[member]);
    }};
    auto const append_key{[](std::string& keys, std::string const& key) {
        std::format_to(std::back_inserter(keys), "{}:{}", keys.empty() ? "" : " ", key);
    }};

    for (auto const& [tag, type] : tags) {
        auto const& projection{*projection_of(type)};
        std::string fields;
        auto const array{type.kind() == LanguageKeyword::enum_array};
        if (array) {
            for (auto value : graph.enums.values(graph.enum_arrays.index_type.type(type.index()))) {
                append_key(fields, text(graph.enums.spelling(value)));
            }
        } else {
            for (auto const member : records.members(type)) {
                if (!records.member_s7[member].flags.exclude()) {
                    append_key(fields, field_key(member));
                }
            }
        }

        source += std::format("(ioj-register-record :{} #({}))\n", tag, fields);
        if (!projection.constructor) {
            continue;
        }

        std::string arguments;
        std::string build{"#f"};
        if (array) {
            arguments = fields;
        } else {
            auto const parameters{records.constructor_members[type.index()]};
            for (auto const member : parameters) {
                if (records.member_s7[member].flags.exclude()) {
                    return err<Result>(diagnostics.add<DiagnosticKind::excluded_constructor_member>(
                        {}, text(graph.name(type)), text(records.member_name[member])));
                }
                append_key(arguments, field_key(member));
            }

            if (arguments != fields) {
                build = std::format("(lambda ($args) (vector :{}", tag);
                for (auto const member : records.members(type)) {
                    if (records.member_s7[member].flags.exclude()) {
                        continue;
                    }

                    auto const it{std::ranges::find(parameters, member)};
                    if (it != parameters.end()) {
                        build += std::format(" (vector-ref $args {})", it - parameters.begin() + 1);
                        continue;
                    }

                    auto const value{records.member_initializer[member]};
                    auto const nested{records.member_type.type(member)};
                    if (value.kind == InitializerKind::type_default) {
                        auto const& target{records.s7_projection[nested.index()]};
                        if (target && target->constructor) {
                            build += std::format(" ({})", text(target->tag));
                            continue;
                        }
                    } else if (value.kind != InitializerKind::target) {
                        build += " " + scheme_expression(
                                           diagnostics.strings(), semantic.initializers, value);
                        continue;
                    }

                    return err<Result>(diagnostics.add<DiagnosticKind::missing_s7_default>(
                        {},
                        text(graph.name(type)),
                        text(records.member_name[member]),
                        text(graph.name(nested))));
                }
                build += "))";
            }
        }

        exports += " " + tag;
        source += std::format("(define {} (ioj-constructor :{} #({}) {} {}))\n",
                              tag,
                              tag,
                              arguments,
                              projection.positional ? "#t" : "#f",
                              build);
    }

    return ok<Result>(";; Generated by LispB. Do not edit.\n"
                      "(import \"Libraries/records.scm\" ioj-register-record ioj-constructor)\n\n"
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
