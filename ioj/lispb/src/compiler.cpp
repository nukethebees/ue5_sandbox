#include <lispb/compiler.h>

#include "documentation.h"
#include "schema_analysis.h"
#include "validation.h"

#include <lispb/compilation.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/generator.h>
#include <lispb/language_keyword.h>
#include <lispb/project.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/indices.h>
#include <lispb/syntax/lexer.h>
#include <lispb/syntax/parser.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/token_range.h>
#include <lispb/syntax/tokens.h>
#include <lispb/temporary_string_scope.h>

#include <algorithm>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace lispb {

struct Compiler::CompilationFile {
    ProjectModuleId module;
    SourceFileId source;
    TokenRange tokens;
    HandleRange roots;
};

auto Compiler::load_files(Project const& project, ProjectModuleId target)
    -> ErrorOr<std::vector<CompilationFile>> {
    using Result = ErrorOr<std::vector<CompilationFile>>;

    auto const closure{project.closure(target)};
    std::vector<CompilationFile> files;
    files.reserve(closure.size());

    for (auto module : closure) {
        auto const& path{project.source(module)};
        auto file{sources_.load(
            diagnostics_, path, path.lexically_relative(project.root).generic_string())};
        if (!file) {
            return err<Result>(diagnostics_.add_context<DiagnosticKind::cannot_load_module>(
                {}, file.error(), project.module_name(module)));
        }

        files.push_back({module, *file, {}, {}});
    }

    return ok<Result>(std::move(files));
}

auto Compiler::scan(std::span<CompilationFile> files, Tokens& tokens) -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto& file : files) {
        ASSIGN_OR_RETURN(file.tokens, lex(diagnostics_, sources_, tokens, file.source));
    }

    return {};
}

auto Compiler::parse(std::span<CompilationFile> files, Tokens& tokens, Forms& forms)
    -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto& file : files) {
        auto roots{Parser{diagnostics_, strings_, tokens, forms, file.tokens}.parse()};
        RETURN_IF_ERROR(roots);

        file.roots = *roots;
        forms.cache_forms(file.source, *roots);
    }

    return {};
}

auto Compiler::evaluate(Project const& project,
                        std::span<CompilationFile const> files,
                        Tokens const& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        SchemaAnalyzer& analysis) -> DiagnosticId {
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
                    return diagnostics_.add<DiagnosticKind::expected_import_module_name>(
                        forms.token_span(tokens, form));
                }

                auto text_result{forms.text(
                    diagnostics_, sources_, tokens, forms.child(form, 1), "import module")};
                RETURN_IF_ERROR(text_result);

                auto provider{project.find_module(*text_result)};
                if (!provider || !std::ranges::contains(project.imports(module), *provider)) {
                    return diagnostics_
                        .add<DiagnosticKind::import_requires_a_direct_manifest_dependency>(
                            forms.token_span(tokens, form));
                }

                auto range{exports[provider->value]};
                auto names{std::span{exported}.subspan(range.offset, range.count)};

                for (auto requested : forms.children(form).subspan(2)) {
                    auto name_result{
                        forms.identifier(diagnostics_, sources_, tokens, requested, "import name")};
                    RETURN_IF_ERROR(name_result);
                    auto name{*name_result};

                    auto found{std::ranges::find_if(
                        names, [&](auto id) { return evaluator.binding(id).name == name; })};
                    if (found == names.end()) {
                        return diagnostics_.add<DiagnosticKind::module_does_not_export>(
                            forms.token_span(tokens, requested),
                            project.module_name(*provider),
                            strings_.view(name));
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
                forms.identifier(diagnostics_, sources_, tokens, form, "export name")};
            RETURN_IF_ERROR(identifier_result2);

            auto id{evaluator.lookup(file, *identifier_result2)};
            if (!id) {
                return diagnostics_.add<DiagnosticKind::cannot_export_an_unbound_name>(
                    forms.token_span(tokens, form));
            }

            exported.push_back(*id);
        }

        exports[module.value] = {start, static_cast<std::uint32_t>(exported.size()) - start};
    }

    return {};
}

void Compiler::reset_compilation() {
    diagnostics_.clear();
    expansions_.clear();
    strings_.reset_temporary();
    sources_.refresh();
}

auto Compiler::analyze(Project const& project, ProjectModuleId target) -> ErrorOr<AnalyzedSchema> {
    using Result = ErrorOr<AnalyzedSchema>;
    auto files{load_files(project, target)};
    RETURN_IF_ERROR(files);

    Tokens tokens;
    RETURN_IF_ERROR(scan(*files, tokens));

    Forms forms;
    RETURN_IF_ERROR(parse(*files, tokens, forms));

    Evaluator evaluator{diagnostics_, sources_, tokens, forms, expansions_};
    SchemaAnalyzer analysis{diagnostics_, sources_, tokens, forms, evaluator};
    RETURN_IF_ERROR(evaluate(project, *files, tokens, forms, evaluator, analysis));

    return analysis.analyze();
}

auto Compiler::compile(Project const& project, ProjectModuleId target) -> ErrorOr<CompiledTarget> {
    using Result = ErrorOr<CompiledTarget>;
    reset_compilation();
    TemporaryStringScope temporary_strings{strings_};

    auto analyzed{analyze(project, target)};
    RETURN_IF_ERROR(analyzed);
    auto const& graph{analyzed->graph};

    cpp::CppTypes types{strings_};
    auto output{detail::resolve_cpp_export(diagnostics_, graph, std::move(analyzed->cpp), types)};
    RETURN_IF_ERROR(output);

    cpp::CppIR ir{strings_, types};
    cpp::ModuleLowerer lowerer{diagnostics_, ir, graph};
    auto const modules{lowerer.lower_modules(std::move(*output))};
    RETURN_IF_ERROR(modules);

    cpp::ModuleRenderer renderer{diagnostics_, ir};
    auto rendered{renderer.render_modules(*modules)};
    RETURN_IF_ERROR(rendered);

    Compilation compilation;
    auto publication{publication_options(project, target)};
    cpp::FileFormatter formatter{diagnostics_, publication.path_base};
    RETURN_IF_ERROR(formatter.format_files(*rendered));

    collect_cpp_artifacts(compilation, *rendered);
    RETURN_IF_ERROR(generate_constructors(
        diagnostics_, compilation, project, graph, analyzed->constructors_path));
    RETURN_IF_ERROR(generate_documentation(diagnostics_, compilation, project, target, graph));

    return ok<Result>(std::move(compilation), std::move(publication));
}
}
