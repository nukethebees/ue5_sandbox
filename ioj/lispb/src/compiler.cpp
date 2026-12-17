#include <lispb/compiler.h>

#include "compiler_stages.h"
#include "schema_analysis.h"

#include <lispb/compilation.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/generated_file.h>
#include <lispb/generator.h>
#include <lispb/language_keyword.h>
#include <lispb/project.h>
#include <lispb/project_module_id.h>
#include <lispb/publication_options.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/parser.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
#include <lispb/temporary_string_scope.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace lispb {
namespace {

struct ArtifactCollector {
    Project const& project;
    ProjectModuleId target;
    schema::TypeGraph const& graph;
    Diagnostics& diagnostics;
    Compilation& compilation;

    auto publication_options() const -> PublicationOptions;
    void collect_cpp_artifacts(std::span<cpp::GeneratedFile> rendered);
    auto generate_constructors(StringId path) -> DiagnosticId;
    auto generate_documentation() -> DiagnosticId;

  private:
    auto documentation_roots(std::span<StringId const> roots)
        -> ErrorOr<std::vector<schema::TypeId>>;
    auto scheme_reference(std::vector<schema::TypeId> records) const -> std::string;
};

auto ArtifactCollector::documentation_roots(std::span<StringId const> roots)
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
            return err<Result>(diagnostics.add<DiagnosticKind::unknown_documentation_root>(
                {}, strings.view(root)));
        }
    }

    return ok<Result>(std::move(records));
}

auto ArtifactCollector::scheme_reference(std::vector<schema::TypeId> records) const -> std::string {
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

            auto const& key{path.key};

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

auto ArtifactCollector::generate_documentation() -> DiagnosticId {
    using Result = DiagnosticId;

    auto const documentation{project.documentation.view().resolve()};
    auto const count{documentation.num()};

    for (std::uint32_t i{}; i < count; ++i) {
        if (documentation.targets()[i] != target) {
            continue;
        }

        auto const range{documentation.roots()[i]};
        auto const roots{std::span{project.documentation_roots}.subspan(range.offset, range.count)};
        auto records_result{documentation_roots(roots)};
        RETURN_IF_ERROR(records_result);
        auto records{std::move(*records_result)};

        std::filesystem::path path{project.strings().view(documentation.paths()[i])};
        if (!path.empty()) {
            compilation.add_text(std::move(path), scheme_reference(std::move(records)));
        }

        return {};
    }

    return {};
}

} // namespace

auto EntryLoader::load_files(ProjectModuleId target) -> ErrorOr<std::vector<CompilationFile>> {
    using Result = ErrorOr<std::vector<CompilationFile>>;

    auto const closure{project.closure(target)};
    std::vector<CompilationFile> files;
    files.reserve(closure.size());

    for (auto module : closure) {
        auto const& path{project.source(module)};
        auto file{sources.load(
            diagnostics, path, path.lexically_relative(project.root).generic_string())};
        if (!file) {
            return err<Result>(diagnostics.add_context<DiagnosticKind::cannot_load_module>(
                {}, file.error(), project.module_name(module)));
        }

        files.push_back({module, *file, {}, {}});
    }

    return ok<Result>(std::move(files));
}

auto EntryScanner::scan(std::span<CompilationFile> files) -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto& file : files) {
        ASSIGN_OR_RETURN(file.tokens, lex(diagnostics, sources, tokens, file.source));
    }

    return {};
}

auto EntryParser::parse(std::span<CompilationFile> files) -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto& file : files) {
        auto roots{Parser{diagnostics, strings, tokens, forms, file.tokens}.parse()};
        RETURN_IF_ERROR(roots);

        file.roots = *roots;
        forms.cache_forms(file.source, *roots);
    }

    return {};
}

auto EntryEvaluator::evaluate(std::span<CompilationFile const> files, SchemaAnalyzer& analysis)
    -> DiagnosticId {
    using Result = DiagnosticId;

    std::vector<HandleRange> exports(project.module_count());
    std::vector<BindingId> exported;

    for (auto const& current : files) {
        auto const module{current.module};
        auto const file{current.source};
        auto const roots{current.roots};
        std::vector<lispb::FormId> body;
        std::vector<lispb::FormId> export_names;

        for (auto form : forms.items(roots)) {
            auto kind{forms.head_keyword(tokens, form)};
            if (kind == LanguageKeyword::export_names) {
                export_names.append_range(forms.children(form).subspan(1));
            } else if (kind == LanguageKeyword::import_names) {
                if (forms.children(form).size() < 3) {
                    return diagnostics.add<DiagnosticKind::expected_import_module_name>(
                        forms.token_span(tokens, form));
                }

                auto text_result{forms.text(
                    diagnostics, sources, tokens, forms.child(form, 1), "import module")};
                RETURN_IF_ERROR(text_result);

                auto provider{project.find_module(*text_result)};
                if (!provider || !std::ranges::contains(project.imports(module), *provider)) {
                    return diagnostics
                        .add<DiagnosticKind::import_requires_a_direct_manifest_dependency>(
                            forms.token_span(tokens, form));
                }

                auto range{exports[provider->value]};
                auto names{std::span{exported}.subspan(range.offset, range.count)};

                for (auto requested : forms.children(form).subspan(2)) {
                    auto name_result{
                        forms.identifier(diagnostics, sources, tokens, requested, "import name")};
                    RETURN_IF_ERROR(name_result);
                    auto name{*name_result};

                    auto found{std::ranges::find_if(
                        names, [&](auto id) { return evaluator.binding(id).name == name; })};
                    if (found == names.end()) {
                        return diagnostics.add<DiagnosticKind::module_does_not_export>(
                            forms.token_span(tokens, requested),
                            project.module_name(*provider),
                            sources.strings().view(name));
                    }

                    RETURN_IF_ERROR(evaluator.import(file, *found, requested));
                }
            } else {
                body.push_back(form);
            }
        }

        auto expand_forms_result{evaluator.expand_forms(forms.range(body))};
        RETURN_IF_ERROR(expand_forms_result);
        RETURN_IF_ERROR(analysis.bind_file(file, forms.items(*expand_forms_result)));

        auto start{static_cast<std::uint32_t>(exported.size())};

        for (auto form : export_names) {
            auto identifier_result2{
                forms.identifier(diagnostics, sources, tokens, form, "export name")};
            RETURN_IF_ERROR(identifier_result2);

            auto id{evaluator.lookup(file, *identifier_result2)};
            if (!id) {
                return diagnostics.add<DiagnosticKind::cannot_export_an_unbound_name>(
                    forms.token_span(tokens, form));
            }

            exported.push_back(*id);
        }

        exports[module.value] = {start, static_cast<std::uint32_t>(exported.size()) - start};
    }

    return {};
}

auto ArtifactCollector::publication_options() const -> PublicationOptions {
    PublicationOptions publication{.path_base = project.root,
                                   .output_root = project.output_path(target),
                                   .entry = std::string{project.module_name(target)}};
    auto const count{project.module_count()};

    for (std::uint32_t index{}; index < count; ++index) {
        auto const module{ProjectModuleId{index}};
        publication.entries.emplace(project.module_name(module));
        auto root{project.output_path(module)};
        if (!std::ranges::contains(publication.output_roots, root)) {
            publication.output_roots.push_back(std::move(root));
        }
    }

    return publication;
}

void ArtifactCollector::collect_cpp_artifacts(std::span<cpp::GeneratedFile> rendered) {
    for (auto& file : rendered) {
        compilation.add_text(std::move(file.path), std::move(file.content));
    }
}

auto ArtifactCollector::generate_constructors(StringId path) -> DiagnosticId {
    using Result = DiagnosticId;

    if (path.value) {
        auto constructors{cpp::scheme_constructors(diagnostics, graph)};
        RETURN_IF_ERROR(constructors);
        compilation.add_text(project.strings().view(path), std::move(*constructors));
    }

    return {};
}

void Compiler::reset_compilation() {
    diagnostics_.clear();
    expansions_.clear();
    strings_.reset_temporary();
    sources_.refresh();
}

auto Compiler::compile(Project const& project, ProjectModuleId target) -> ErrorOr<CompiledTarget> {
    using Result = ErrorOr<CompiledTarget>;

    reset_compilation();
    TemporaryStringScope temporary_strings{strings_};

    EntryLoader loader{project, sources_, diagnostics_};
    auto files{loader.load_files(target)};
    RETURN_IF_ERROR(files);

    Tokens tokens;
    EntryScanner scanner{sources_, tokens, diagnostics_};
    RETURN_IF_ERROR(scanner.scan(*files));

    Forms forms;
    EntryParser parser{strings_, tokens, forms, diagnostics_};
    RETURN_IF_ERROR(parser.parse(*files));

    Evaluator evaluator{diagnostics_, sources_, tokens, forms, expansions_};
    Declarations declarations{strings_};
    SchemaAnalyzer analysis{diagnostics_, sources_, tokens, forms, evaluator, declarations};
    EntryEvaluator entry{project, sources_, tokens, forms, evaluator, diagnostics_};
    RETURN_IF_ERROR(entry.evaluate(*files, analysis));

    Manifest manifest{manifest_schema_version, declarations, {}};
    RETURN_IF_ERROR(analysis.analyze(manifest));

    auto const graph{schema::resolve_type_graph(diagnostics_, manifest)};
    RETURN_IF_ERROR(graph);

    cpp::CppIR ir{strings_, declarations.cpp_types};
    cpp::ModuleLowerer lowerer{diagnostics_, ir, *graph};
    auto const modules{lowerer.lower_modules(manifest)};
    RETURN_IF_ERROR(modules);

    cpp::ModuleRenderer renderer{diagnostics_, ir};
    auto rendered{renderer.render_modules(*modules)};
    RETURN_IF_ERROR(rendered);

    Compilation compilation;
    ArtifactCollector artifacts{project, target, *graph, diagnostics_, compilation};
    auto publication{artifacts.publication_options()};
    cpp::FileFormatter formatter{diagnostics_, publication.path_base};
    RETURN_IF_ERROR(formatter.format_files(*rendered));

    artifacts.collect_cpp_artifacts(*rendered);
    RETURN_IF_ERROR(artifacts.generate_constructors(declarations.constructors_path));
    RETURN_IF_ERROR(artifacts.generate_documentation());

    return ok<Result>(std::move(compilation), std::move(publication));
}
}
