#include <lispb/compiler.h>

#include "compiler_stages.h"
#include "schema_analysis.h"
#include <ioj/expected.h>

#include <lispb/compilation.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/generator.h>
#include <lispb/language_keyword.h>
#include <lispb/project.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/registered_types.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/parser.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/temporary_string_scope.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace lispb {

static auto documentation_roots(Diagnostics& diagnostics,
                                schema::TypeGraph const& graph,
                                std::span<StringId const> roots)
    -> ErrorOr<std::vector<schema::TypeId>> {
    using Result = ErrorOr<std::vector<schema::TypeId>>;

    auto& store{graph.declarations()};
    auto& strings{graph.strings()};
    std::vector<schema::TypeId> records;
    for (auto const root : roots) {
        auto const before{records.size()};
        for (auto const type : graph.types()) {
            auto const record{graph.source_declaration(type)};
            if (record.value && record.kind() == lispb::LanguageKeyword::record &&
                store.records.s7_projection[record] &&
                store.records.s7_projection[record]->tag == root) {
                records.push_back(type);
            }
        }

        if (before == records.size()) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::unknown_documentation_root>(
                {}, strings.view(root)));
        }
    }

    return ioj::ok<Result>(std::move(records));
}

static auto scheme_reference(schema::TypeGraph const& graph, std::vector<schema::TypeId> records)
    -> std::string {
    auto& store{graph.declarations()};
    auto& strings{graph.strings()};
    auto const& fields{store.child_occurrences};
    std::string result{"# Scheme settings reference\n"};
    for (std::size_t index{}; index < records.size(); ++index) {
        auto const type{records[index]};
        auto const record{graph.source_declaration(type)};

        result += "\n## `";
        result += strings.view(store.records.s7_projection[record]->tag);
        result += "`\n\n| Member | Type | Enum values |\n| --- | --- | --- |\n";
        for (auto const& path : graph.definitions().records.arguments[graph.definition(type)]) {
            auto const member{path.member};
            if (path.kind == schema::ArgumentKind::excluded) {
                continue;
            }

            auto const key{schema::scheme_field_name(graph, member)};

            auto const occurrence{graph.resolved(path.module, fields.type[member])};
            auto const member_type{graph.occurrences().type[occurrence]};
            result += store.records.s7_projection[record]->positional ? "| `" : "| `:";
            result += key + "` | `";
            result += strings.view(graph.name(member_type));
            result += "` |";
            auto const enumeration{graph.source_declaration(member_type)};
            if (enumeration.value && enumeration.kind() == lispb::LanguageKeyword::record &&
                store.records.s7_projection[enumeration] &&
                std::find(records.begin(), records.end(), member_type) == records.end()) {
                records.push_back(member_type);
            }

            if (enumeration.value && enumeration.kind() == lispb::LanguageKeyword::enum_) {
                for (auto const value : store.items(store.enums.values[enumeration])) {
                    result += " `'";
                    result += strings.view(store.enumerators.serialized_name[value].value_or(
                        store.enumerators.name[value]));
                    result += '`';
                }
            }
            result += " |\n";
        }
    }

    return result;
}

static auto generate_documentation(Diagnostics& diagnostics,
                                   Compilation& compilation,
                                   Project const& project,
                                   ProjectModuleId target,
                                   schema::TypeGraph const& graph) -> DiagnosticId {
    auto const documentation{project.documentation.view().resolve()};
    auto const count{documentation.num()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (documentation.targets()[i] != target) {
            continue;
        }

        auto const range{documentation.roots()[i]};
        auto const roots{std::span{project.documentation_roots}.subspan(range.offset, range.count)};
        auto records_result{documentation_roots(diagnostics, graph, roots)};
        if (!records_result) {
            return records_result.error();
        }
        auto records{std::move(*records_result)};
        std::filesystem::path path{project.strings().view(documentation.paths()[i])};
        if (!path.empty()) {
            compilation.add_text(std::move(path), scheme_reference(graph, std::move(records)));
        }
        return {};
    }
    return {};
}

void Compiler::reset_compilation() {
    diagnostics_.clear();
    sources_.clear_expansions();
    strings_.reset_temporary();
    sources_.refresh();
}
auto load_files(Project const& project,
                ProjectModuleId target,
                Sources& sources,
                Diagnostics& diagnostics) -> ErrorOr<std::vector<CompilationFile>> {
    using Result = ErrorOr<std::vector<CompilationFile>>;
    auto closure{project.closure(diagnostics, target)};
    if (!closure) {
        return ioj::err<Result>(closure.error());
    }
    std::vector<CompilationFile> files;
    files.reserve(closure->size());
    for (auto module : *closure) {
        auto const& path{project.source(module)};
        auto file{sources.load(
            diagnostics, path, path.lexically_relative(project.root).generic_string())};
        if (!file) {
            return ioj::err<Result>(diagnostics.add_context<DiagnosticKind::cannot_load_module>(
                {}, file.error(), project.module_name(module)));
        }
        files.push_back({module, *file, {}, {}});
    }
    return ioj::ok<Result>(std::move(files));
}
auto scan(Sources& sources,
          Tokens& tokens,
          std::span<CompilationFile> files,
          Diagnostics& diagnostics) -> DiagnosticId {
    for (auto& file : files) {
        auto range{lex(diagnostics, sources, tokens, file.source)};
        if (!range) {
            return range.error();
        }
        file.tokens = *range;
    }
    return {};
}
auto parse(Sources& sources,
           Tokens& tokens,
           Forms& forms,
           std::span<CompilationFile> files,
           Diagnostics& diagnostics) -> DiagnosticId {
    for (auto& file : files) {
        auto roots{Parser{diagnostics, sources.strings(), tokens, forms, file.tokens}.parse()};
        if (!roots) {
            return roots.error();
        }
        file.roots = *roots;
        forms.cache_forms(file.source, *roots);
    }
    return {};
}
auto EntryEvaluator::evaluate(std::span<CompilationFile const> files, ProjectModuleId entry)
    -> ErrorOr<EntryForms> {
    using Result = ErrorOr<EntryForms>;

    std::vector<lispb::HandleRange> exports(project.module_count());
    std::vector<lispb::BindingId> exported;
    EntryForms result;
    auto registry{project.find_module(project.strings().view(project.registry(entry)))};
    for (auto const& current : files) {
        auto const module{current.module};
        auto const file{current.source};
        auto const roots{current.roots};
        std::vector<lispb::FormId> body;
        std::vector<lispb::FormId> export_names;
        std::vector<BindingId> selected;
        auto select = [&](lispb::BindingId id) {
            if (evaluator.binding(id).kind == lispb::BindingKind::declaration &&
                !std::ranges::contains(selected, id)) {
                selected.push_back(id);
            }
        };
        for (auto form : forms.items(roots)) {
            auto kind{forms.head_keyword(tokens, form)};
            if (kind == LanguageKeyword::export_names) {
                export_names.append_range(forms.children(form).subspan(1));
            } else if (kind == LanguageKeyword::import_names) {
                if (forms.children(form).size() < 3) {
                    return ioj::err<Result>(
                        diagnostics.add<DiagnosticKind::expected_import_module_name>(
                            forms.token_span(tokens, form)));
                }
                auto text_result{forms.text(
                    diagnostics, sources, tokens, forms.child(form, 1), "import module")};
                if (!text_result) {
                    return ioj::err<Result>(text_result.error());
                }
                auto provider{project.find_module(*text_result)};
                if (!provider || !std::ranges::contains(project.imports(module), *provider)) {
                    return ioj::err<Result>(
                        diagnostics
                            .add<DiagnosticKind::import_requires_a_direct_manifest_dependency>(
                                forms.token_span(tokens, form)));
                }
                auto range{exports[provider->value]};
                auto names{std::span{exported}.subspan(range.offset, range.count)};
                for (auto requested : forms.children(form).subspan(2)) {
                    auto name_result{
                        forms.identifier(diagnostics, sources, tokens, requested, "import name")};
                    if (!name_result) {
                        return ioj::err<Result>(name_result.error());
                    }
                    auto name{*name_result};
                    auto found{std::ranges::find_if(
                        names, [&](auto id) { return evaluator.binding(id).name == name; })};
                    if (found == names.end()) {
                        return ioj::err<Result>(
                            diagnostics.add<DiagnosticKind::module_does_not_export>(
                                forms.token_span(tokens, requested),
                                project.module_name(*provider),
                                sources.strings().view(name)));
                    }
                    if (auto error{evaluator.import(
                            diagnostics, sources, tokens, forms, file, *found, requested)};
                        error.value) {
                        return ioj::err<Result>(FailureId::make(error));
                    }

                    select(*found);
                }
            } else {
                body.push_back(form);
            }
        }
        auto expand_forms_result{
            lispb::expand_forms(diagnostics, sources, tokens, forms, evaluator, forms.range(body))};
        if (!expand_forms_result) {
            return ioj::err<Result>(expand_forms_result.error());
        }
        auto expanded{*expand_forms_result};
        for (std::size_t index{}; index < expanded.count; ++index) {
            auto form{forms.items(expanded)[index]};
            auto head{forms.head(sources.strings(), tokens, form)};
            auto const word{forms.head_keyword(tokens, form)};
            if ((!word || !is_declaration_form(*word)) || forms.children(form).size() < 2) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::unknown_top_level_lispb_declaration>(
                        forms.token_span(tokens, form), head));
            }
            auto identifier_result{forms.identifier(
                diagnostics, sources, tokens, forms.child(form, 1), "declaration name")};
            if (!identifier_result) {
                return ioj::err<Result>(identifier_result.error());
            }
            auto name{*identifier_result};
            auto id_result{evaluator.bind(diagnostics,
                                          sources,
                                          tokens,
                                          forms,
                                          file,
                                          name,
                                          lispb::BindingKind::declaration,
                                          form)};
            if (!id_result) {
                return ioj::err<Result>(id_result.error());
            }
            auto id{*id_result};
            select(id);
        }
        auto start{static_cast<std::uint32_t>(exported.size())};
        for (auto form : export_names) {
            auto identifier_result2{
                forms.identifier(diagnostics, sources, tokens, form, "export name")};
            if (!identifier_result2) {
                return ioj::err<Result>(identifier_result2.error());
            }
            auto id{evaluator.lookup(file, *identifier_result2)};
            if (!id) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::cannot_export_an_unbound_name>(
                        forms.token_span(tokens, form)));
            }
            exported.push_back(*id);
        }
        exports[module.value] = {start, static_cast<std::uint32_t>(exported.size()) - start};
        if (registry == module) {
            result.registry = selected;
        }
        if (module == entry) {
            result.declarations = std::move(selected);
        }
    }
    return ioj::ok<Result>(std::move(result));
}
auto EntryAnalysis::register_types(std::span<BindingId const> registry) -> DiagnosticId {
    SchemaAnalyzer schemas;
    for (auto binding : registry) {
        auto const form{evaluator.binding(binding).form};
        auto analyze_type_definition_result{schemas.analyze_type_definition(
            diagnostics, sources, tokens, forms, evaluator, form, manifest.types)};
        if (!analyze_type_definition_result) {
            return analyze_type_definition_result.error();
        }
        auto [name, type]{*analyze_type_definition_result};
        if (!manifest.types.bind(name, type)) {
            return diagnostics.add<DiagnosticKind::duplicate_registry_type>(
                forms.token_span(tokens, form));
        }
    }
    return {};
}
auto EntryAnalysis::analyze_declarations(EntryForms const& selected) -> DiagnosticId {
    SchemaAnalyzer schemas;
    for (auto const binding : selected.declarations) {
        auto const form{evaluator.binding(binding).form};
        auto head{forms.head(sources.strings(), tokens, form)};
        if (forms.head_keyword(tokens, form) == LanguageKeyword::type) {
            if (!std::ranges::contains(selected.registry, binding)) {
                auto analyze_type_definition_result{schemas.analyze_type_definition(
                    diagnostics, sources, tokens, forms, evaluator, form, manifest.types)};
                if (!analyze_type_definition_result) {
                    return analyze_type_definition_result.error();
                }
            }
            continue;
        }
        auto const kind{forms.head_keyword(tokens, form)};
        if (!kind) {
            return diagnostics.add<DiagnosticKind::unknown_top_level_lispb_declaration>(
                forms.token_span(tokens, form), head);
        }
        if (*kind != LanguageKeyword::schema_module && *kind != LanguageKeyword::settings_module) {
            return diagnostics.add<DiagnosticKind::expected_a_top_level_declaration>(
                forms.token_span(tokens, form));
        }
        auto analyze_module_result{schemas.analyze_module(
            diagnostics, sources, tokens, forms, evaluator, manifest.declarations, form)};
        if (!analyze_module_result) {
            return analyze_module_result.error();
        }
        manifest.modules.push_back(*analyze_module_result);
    }

    return {};
}
auto resolve_types(Manifest const& manifest, Diagnostics& diagnostics)
    -> ErrorOr<schema::TypeGraph> {
    if (manifest.modules.empty()) {
        return ioj::ok<ErrorOr<schema::TypeGraph>>(manifest.declarations, manifest.types.cpp_types);
    }
    return schema::resolve_type_graph(diagnostics, manifest);
}
static auto publication_options(Project const& project, ProjectModuleId target)
    -> PublicationOptions {
    PublicationOptions publication{.path_base = project.root,
                                   .output_root = project.output_path(target),
                                   .entry = std::string{project.module_name(target)}};
    for (std::uint32_t index{}; index < project.module_count(); ++index) {
        auto const module{ProjectModuleId{index}};
        publication.entries.emplace(project.module_name(module));
        auto root{project.output_path(module)};
        if (!std::ranges::contains(publication.output_roots, root)) {
            publication.output_roots.push_back(std::move(root));
        }
    }
    return publication;
}
static auto collect_artifacts(Project const& project,
                              ProjectModuleId target,
                              Manifest const& manifest,
                              schema::TypeGraph const& graph,
                              std::vector<cpp::GeneratedFile>& rendered,
                              Diagnostics& diagnostics) -> ErrorOr<Compilation> {
    using Result = ErrorOr<Compilation>;

    Compilation compilation;
    for (auto& file : rendered) {
        compilation.add_text(std::move(file.path), std::move(file.content));
    }

    auto const& schemas{manifest.declarations.normal_modules};
    for (auto const module : manifest.modules) {
        if (module.kind() == LanguageKeyword::schema_module &&
            schemas.s7_constructors[schemas.index(module)]) {
            auto const settings{schemas.settings[schemas.index(module)]};
            auto const path{manifest.declarations.module_settings_store.header[settings]};
            auto scheme_constructors_result{cpp::scheme_constructors(diagnostics, graph)};
            if (!scheme_constructors_result) {
                return ioj::err<Result>(scheme_constructors_result.error());
            }
            compilation.add_text(project.strings().view(path),
                                 std::move(*scheme_constructors_result));
        }
    }

    if (auto error{generate_documentation(diagnostics, compilation, project, target, graph)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }

    return ioj::ok<Result>(std::move(compilation));
}

auto Compiler::compile(Project const& project, ProjectModuleId target) -> ErrorOr<CompiledTarget> {
    using Result = ErrorOr<CompiledTarget>;
    reset_compilation();
    TemporaryStringScope temporary_strings{strings_};
    auto files{load_files(project, target, sources_, diagnostics_)};
    if (!files) {
        return ioj::err<Result>(files.error());
    }
    Tokens tokens;
    if (auto error{scan(sources_, tokens, *files, diagnostics_)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }
    Forms forms;
    if (auto error{parse(sources_, tokens, forms, *files, diagnostics_)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }
    Evaluator evaluator;
    EntryEvaluator evaluation{project, sources_, tokens, forms, evaluator, diagnostics_};
    auto selected{evaluation.evaluate(*files, target)};
    if (!selected) {
        return ioj::err<Result>(selected.error());
    }
    Declarations declarations{strings_};
    cpp::CppTypes cpp_types{strings_};
    RegisteredTypes registered{cpp_types, declarations};
    Manifest manifest{manifest_schema_version, TypeRegistry{registered}, declarations, {}};
    EntryAnalysis analysis{sources_, tokens, forms, evaluator, diagnostics_, manifest};
    if (auto error{analysis.register_types(selected->registry)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }
    if (auto error{analysis.analyze_declarations(*selected)}; error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }
    auto graph{resolve_types(manifest, diagnostics_)};
    if (!graph) {
        return ioj::err<Result>(graph.error());
    }
    cpp::CppIR ir{strings_, cpp_types};
    auto modules{cpp::lower_modules(diagnostics_, ir, manifest, *graph)};
    if (!modules) {
        return ioj::err<Result>(modules.error());
    }
    auto rendered{cpp::render_modules(diagnostics_, ir, *modules)};
    if (!rendered) {
        return ioj::err<Result>(rendered.error());
    }
    auto publication{publication_options(project, target)};
    if (auto error{cpp::format_files(diagnostics_, *rendered, publication.path_base)};
        error.value) {
        return ioj::err<Result>(FailureId::make(error));
    }
    auto compilation{collect_artifacts(project, target, manifest, *graph, *rendered, diagnostics_)};
    if (!compilation) {
        return ioj::err<Result>(compilation.error());
    }
    return ioj::ok<Result>(std::move(*compilation), std::move(publication));
}
}
