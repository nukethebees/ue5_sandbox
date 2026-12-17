#include <lispb/generator.h>

#include "declaration_emission.h"
#include "enum_array_lowering.h"
#include "format_generated.h"
#include "lowering.h"
#include "lowering_context.h"
#include "record_reader_lowering.h"
#include <ioj/expected.h>

#include <lispb/compilation.h>
#include <lispb/complete_dependencies.h>
#include <lispb/cpp/cpp_file_flags.h>
#include <lispb/cpp/cpp_files.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_renderer.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/include_style.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/modules.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/diagnostics.h>
#include <lispb/generated_file.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/path_utils.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/normal_module_schemas.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/packed_named_code_schemas.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/settings_module_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/declarations/tagged_union_schemas.h>
#include <lispb/schema/declarations/type_reference_kind.h>
#include <lispb/schema/enum_types.h>
#include <lispb/schema/external_types.h>
#include <lispb/schema/facade_types.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/integer_scalar_types.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace lispb::cpp {
namespace {

template <typename>
inline constexpr bool unlowered_declaration_schema{false};

auto declaration_emission_order(Declarations const& store,
                                ModuleHandle module,
                                std::span<DeclarationHandle const> declarations,
                                schema::TypeGraph const& graph,
                                lispb::detail::CompleteDependencies const& complete)
    -> std::vector<std::size_t> {
    std::map<DeclarationHandle, std::size_t> indices;
    auto const count{declarations.size()};
    for (std::size_t index{}; index < count; ++index) {
        indices.emplace(declarations[index], index);
    }
    std::vector<std::size_t> order;
    std::vector<bool> emitted(count);
    order.reserve(count);
    auto visit = [&](auto&& self, std::size_t index) -> void {
        if (emitted[index]) {
            return;
        }
        emitted[index] = true;
        auto const type{graph.find_declared(module, declaration_name(store, declarations[index]))};
        if (type) {
            for (auto const dependency : graph.dependencies_of(*type)) {
                auto const node{dependency};
                auto const found{indices.find(graph.source_declaration(node))};
                if (graph.module(node) != module || found == indices.end()) {
                    continue;
                }
                self(self, found->second);
            }
            for (auto const dependency : complete.of(*type)) {
                auto const node{dependency};
                auto const found{indices.find(graph.source_declaration(node))};
                if (graph.module(node) == module && found != indices.end()) {
                    self(self, found->second);
                }
            }
        }
        order.push_back(index);
    };
    for (std::size_t index{}; index < count; ++index) {
        visit(visit, index);
    }
    return order;
}

class ModuleLowering : public CppIRBuilder {
  public:
    explicit ModuleLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    /* **************************************** */
    // Module emission
    /* **************************************** */
    auto generated_forward_declarations(ModuleHandle module, schema::TypeGraph const& graph)
        -> detail::DeclarationEmission {
        std::set<schema::TypeId> targets;
        for (auto const use : graph.type_uses()) {
            auto const signature{lispb::detail::is_record_signature(use, graph)};
            if (graph.module(use) == module &&
                uses_forward_declaration(graph.target(use),
                                         graph,
                                         signature ? graph.kind(use)
                                                   : TypeReferenceKind::ordinary) &&
                (graph.module(
                     graph.occurrences().type[graph.occurrences().index(graph.target(use))]) ==
                     module ||
                 (signature && uses_cross_module_signature_forward_declaration(
                                   graph.target(use), graph.kind(use), graph)))) {
                targets.insert(
                    graph.occurrences().type[graph.occurrences().index(graph.target(use))]);
            }
        }
        auto decls{node_list()};
        auto prefix{node_list()};
        for (auto const target : targets) {
            auto const node{target};
            auto const namespace_name{std::string{text_view(graph.namespace_name(node))}};
            auto declaration{forward_declaration(
                name(text_view(graph.cpp_spelling(node))
                         .substr(namespace_name.empty() ? 0 : namespace_name.size() + 2)),
                *forward_declaration_kind(node, graph))};
            if (graph.module(node) == module) {
                decls.add(declaration);
            } else if (namespace_name.empty()) {
                prefix.add(declaration);
            } else {
                auto children{node_list()};
                children.add(declaration);
                prefix.add(namespace_node(store_text(namespace_name), children.build()));
            }
        }
        return {.header_prefix = prefix.build(), .header = decls.build()};
    }
};

} // namespace

auto scheme_constructors(Diagnostics& diagnostics, schema::TypeGraph const& graph)
    -> ErrorOr<std::string> {
    using Result = ErrorOr<std::string>;

    auto const& store{graph.declarations()};
    auto const projection_of{[&](DeclarationHandle id) -> auto const& {
        return id.kind() == LanguageKeyword::enum_array ? store.enum_arrays.s7_projection[id]
                                                        : store.records.s7_projection[id];
    }};
    auto const text{[&](StringId id) { return std::string{graph.strings().view(id)}; }};
    std::map<std::string, schema::TypeId> tags;
    std::set<std::string> functions{"ioj-constructor",
                                    "ioj-logic-record",
                                    "copy-with",
                                    "record-ref",
                                    "record-set!",
                                    "deep-copy",
                                    "import",
                                    "export"};
    for (auto const type : graph.types()) {
        auto const record{graph.source_declaration(type)};
        if (!record.value) {
            continue;
        }
        if ((record.kind() != LanguageKeyword::record &&
             record.kind() != LanguageKeyword::enum_array) ||
            !projection_of(record)) {
            continue;
        }
        auto const& projection{*projection_of(record)};
        auto const tag{text(projection.tag)};
        if (tag.empty() ||
            tag.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_?!") !=
                std::string::npos ||
            (tag.front() >= '0' && tag.front() <= '9')) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::invalid_s7_constructor_tag>({}, tag));
        }
        if (!tags.emplace(tag, type).second) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::duplicate_s7_record_tag>({}, tag));
        }
        if (projection.constructor) {
            if (!functions.insert(tag).second) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::duplicate_s7_record_function>({}, tag));
            }
        }
    }
    std::string exports;
    std::string source;
    for (auto const& [tag, type] : tags) {
        auto const record{graph.source_declaration(type)};
        std::string fields;
        std::string defaults;
        bool has_defaults{};
        auto const& projection{*projection_of(record)};
        if (record.kind() == LanguageKeyword::enum_array) {
            auto enum_array_field_names_result{
                detail::enum_array_field_names(diagnostics, graph, type)};
            if (!enum_array_field_names_result) {
                return ioj::err<Result>(enum_array_field_names_result.error());
            }
            for (auto const name : std::move(*enum_array_field_names_result)) {
                std::format_to(
                    std::back_inserter(fields), "{}:{}", fields.empty() ? "" : " ", text(name));
            }
        } else {
            for (auto const& path : graph.definitions().records.arguments[graph.definition(type)]) {
                auto const field{path.member};
                if (path.kind == schema::ArgumentKind::excluded) {
                    continue;
                }

                auto const key{schema::scheme_field_name(graph, field)};
                std::format_to(std::back_inserter(fields), "{}:{}", fields.empty() ? "" : " ", key);
                if (path.kind == schema::ArgumentKind::required) {
                    defaults += " #f";
                    continue;
                }
                auto const value{path.default_value};
                auto const& payloads{store.initializers};
                std::string expression;
                switch (value.kind) {
                    case InitializerKind::absent:
                    case InitializerKind::type_default:
                        std::unreachable();
                    case InitializerKind::target:
                        expression = text(payloads.texts[value.index]);
                        break;
                    case InitializerKind::integer:
                        expression = lispb::to_string(payloads.integers[value.index]);
                        break;
                    case InitializerKind::float32:
                        expression = std::format(
                            "{:.17e}", static_cast<double>(payloads.float32_values[value.index]));
                        break;
                    case InitializerKind::float64:
                        expression = std::format("{:.17e}", payloads.float64_values[value.index]);
                        break;
                    case InitializerKind::boolean:
                        expression = value.index != 0 ? "#t" : "#f";
                        break;
                    case InitializerKind::string:
                        expression = "\"";
                        for (auto const c : text(payloads.texts[value.index])) {
                            if (c == '"' || c == '\\') {
                                expression += '\\';
                            }
                            expression += c;
                        }
                        expression += '"';
                        break;
                }
                has_defaults = true;
                defaults += std::format(" (lambda () {})", expression);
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
    return ioj::ok<Result>(";; Generated by LispB. Do not edit.\n"
                           "(import \"Libraries/records.scm\" ioj-constructor ioj-logic-record)\n\n"
                           "(export" +
                           exports + ")\n\n" + source);
}

static auto lower_schema_module(Diagnostics& diagnostics,
                                CppIR& ir,
                                Manifest& manifest,
                                schema::TypeGraph const& graph,
                                ModuleHandle module_id) -> ErrorOr<std::vector<ModuleId>> {
    using Result = ErrorOr<std::vector<ModuleId>>;

    ModuleLowering emitter{ir};
    auto const& complete{graph.complete_dependencies()};
    auto& store{manifest.declarations};
    std::vector<ModuleId> result;
    detail::LoweringContext ctx{ir, diagnostics, store, manifest.types, graph, module_id};
    auto const module{module_id};
    switch (module.kind()) {
        case lispb::LanguageKeyword::schema_module: {

            auto const index{store.normal_modules.index(module)};
            if (store.normal_modules.s7_constructors[index]) {
                return ioj::ok<Result>(std::vector<ModuleId>{});
            }
            auto const settings{store.normal_modules.settings[index]};
            auto const decls{store.expanded_declarations(module)};
            std::vector<detail::DeclarationEmission> emissions;
            emissions.reserve(decls.size() + 1);
            emissions.push_back(emitter.generated_forward_declarations(module_id, graph));
            for (auto const index :
                 declaration_emission_order(store, module_id, decls, graph, complete)) {
                auto const declaration{decls[index]};
                auto lower_declaration = [&]() -> ErrorOr<detail::DeclarationEmission> {
                    using LambdaResult = ErrorOr<detail::DeclarationEmission>;

                    auto const value{declaration};
                    auto const lower_projected_packed =
                        [&](auto const& columns) -> ErrorOr<detail::DeclarationEmission> {
                        using LambdaResult = ErrorOr<detail::DeclarationEmission>;

                        if (!columns.cpp_projection[value]) {
                            return ioj::ok<LambdaResult>(detail::DeclarationEmission{});
                        }
                        return detail::lower_packed_value(
                            ctx, value, *graph.find_declared(module_id, columns.name[value]));
                    };
                    switch (value.kind()) {
                        case LanguageKeyword::integer_scalar:
                            return lower_projected_packed(store.integer_scalars);
                        case LanguageKeyword::record: {
                            if (!store.records.cpp_projection[value]) {
                                return ioj::ok<LambdaResult>(detail::DeclarationEmission{});
                            }
                            if (store.records.packed[value]) {
                                auto lower_packed_value_result{detail::lower_packed_value(
                                    ctx,
                                    value,
                                    *graph.find_declared(module_id, store.records.name[value]))};
                                if (!lower_packed_value_result) {
                                    return ioj::err<LambdaResult>(
                                        lower_packed_value_result.error());
                                }
                                auto result{std::move(*lower_packed_value_result)};
                                if (store.records.s7_projection[value]) {
                                    if (auto error{detail::lower_record_reader(ctx, value, result)};
                                        error.value) {
                                        return ioj::err<LambdaResult>(FailureId::make(error));
                                    }
                                }
                                return ioj::ok<LambdaResult>(std::move(result));
                            }
                            return detail::lower_record(ctx, value);
                        }
                        case LanguageKeyword::tagged_union:
                            return lower_projected_packed(store.tagged_unions);
                        case lispb::LanguageKeyword::table: {

                            return detail::lower_soa_declaration(ctx, value);
                        }
                        case lispb::LanguageKeyword::facade: {

                            return detail::lower_facade(ctx, value);
                        }
                        case LanguageKeyword::enum_array:
                            return detail::lower_enum_array(ctx, value);
                        case lispb::LanguageKeyword::enum_: {
                            return detail::lower_enum(ctx, value, settings);
                        }
                        default:
                            std::unreachable();
                    }
                };
                auto lower_declaration_result{lower_declaration()};
                if (!lower_declaration_result) {
                    return ioj::err<Result>(lower_declaration_result.error());
                }
                emissions.push_back(std::move(*lower_declaration_result));
            }
            auto lowered{detail::assemble_module(ctx, settings, emissions)};
            result.insert(result.end(),
                          std::make_move_iterator(lowered.begin()),
                          std::make_move_iterator(lowered.end()));
            break;
        }
        case lispb::LanguageKeyword::settings_module: {

            auto lowered_result{detail::lower_settings_module(ctx, module)};
            if (!lowered_result) {
                return ioj::err<Result>(lowered_result.error());
            }
            auto lowered{std::move(*lowered_result)};
            result.insert(result.end(),
                          std::make_move_iterator(lowered.begin()),
                          std::make_move_iterator(lowered.end()));
            break;
        }
        default:
            std::unreachable();
    }
    return ioj::ok<Result>(std::move(result));
}

auto lower_modules(Diagnostics& diagnostics,
                   CppIR& ir,
                   Manifest& manifest,
                   schema::TypeGraph const& graph) -> ErrorOr<std::vector<ModuleId>> {
    using Result = ErrorOr<std::vector<ModuleId>>;

    std::vector<ModuleId> result;
    for (auto module : manifest.modules) {
        auto lower_schema_module_result{
            lower_schema_module(diagnostics, ir, manifest, graph, module)};
        if (!lower_schema_module_result) {
            return ioj::err<Result>(lower_schema_module_result.error());
        }
        result.append_range(std::move(*lower_schema_module_result));
    }
    return ioj::ok<Result>(std::move(result));
}

static auto schema_files(CppIR& ir, std::span<ModuleId const> modules) -> std::vector<CppFileId> {
    std::vector<CppFileId> result;
    for (auto const module : modules) {
        auto const row{ir.modules.index(module)};
        for (auto const file : {ir.modules.header[row], ir.modules.source[row]}) {
            if (file.value) {
                auto& flags{ir.files.flags[ir.files.index(file)]};
                flags.set_clang_format_off(false);
                flags.set_format_generated(true);
                result.push_back(file);
            }
        }
    }
    return result;
}

static auto render_files(Diagnostics& diagnostics, CppIR& ir, std::span<CppFileId const> files)
    -> ErrorOr<std::vector<GeneratedFile>> {
    using Result = ErrorOr<std::vector<GeneratedFile>>;

    std::vector<GeneratedFile> result;
    std::set<std::string> paths;
    result.reserve(files.size());
    CppRenderer renderer{ir};
    for (auto const file : files) {
        auto const row{ir.files.index(file)};
        auto path{std::filesystem::path{ir.strings.view(ir.files.path[row])}.lexically_normal()};
        if (!paths.insert(output_path_key(path)).second) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::duplicate_generated_output_path>({},
                                                                                 path.string()));
        }
        ir.merge_adjacent_namespaces(file);
        auto render_result{renderer.render(diagnostics, file)};
        if (!render_result) {
            return ioj::err<Result>(render_result.error());
        }
        result.push_back(
            {std::move(path), std::move(*render_result), ir.files.flags[row].format_generated()});
    }
    return ioj::ok<Result>(std::move(result));
}

auto format_files(Diagnostics& diagnostics,
                  std::span<GeneratedFile> files,
                  std::filesystem::path const& project_root) -> DiagnosticId {
    std::vector<detail::FormatInput> inputs;
    std::vector<GeneratedFile*> selected;
    for (auto& file : files) {
        if (file.format_generated) {
            inputs.push_back({file.content, project_root / file.path});
            selected.push_back(&file);
        }
    }
    auto formatted_result{detail::format_generated(diagnostics, inputs)};
    if (!formatted_result) {
        return formatted_result.error();
    }
    auto formatted{std::move(*formatted_result)};
    auto const count{selected.size()};
    for (std::size_t index{}; index < count; ++index) {
        selected[index]->content = std::move(formatted[index]);
    }
    return {};
}

auto render_modules(Diagnostics& diagnostics, CppIR& ir, std::span<ModuleId const> modules)
    -> ErrorOr<std::vector<GeneratedFile>> {
    return render_files(diagnostics, ir, schema_files(ir, modules));
}

} // namespace lispb::cpp
