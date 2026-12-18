#include <lispb/compiler.h>

#include "cpp_requests.h"
#include "documentation.h"
#include "schema_analysis.h"
#include "validation.h"

#include <lispb/compilation.h>
#include <lispb/compilation_files.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/evaluator.h>
#include <lispb/forms.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/lexer.h>
#include <lispb/parser.h>
#include <lispb/semantic_model.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {

auto Compiler::load_files(compilation_files::View const& files,
                          std::span<std::filesystem::path const> paths,
                          std::filesystem::path const& path_base) -> DiagnosticId {
    auto const names{files.names()};
    auto const sources{files.sources()};
    auto const count{files.num()};

    for (std::uint32_t row{}; row < count; ++row) {
        auto const& path{paths[row]};
        auto const name{strings_.intern(path.stem().string())};
        if (std::ranges::contains(names.first(row), name)) {
            return diagnostics_.add<DiagnosticKind::duplicate_module>({}, strings_.view(name));
        }

        names[row] = name;
        auto const full_path{(path_base / path).lexically_normal()};
        auto file{sources_.load(
            diagnostics_, full_path, full_path.lexically_relative(path_base).generic_string())};
        if (!file) {
            return diagnostics_.add_context<DiagnosticKind::cannot_load_module>(
                {}, file.error(), strings_.view(name));
        }

        sources[row] = *file;
    }

    return {};
}

auto Compiler::scan(compilation_files::View const& files, Tokens& tokens) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const sources{files.sources()};
    auto const ranges{files.tokens()};
    auto const count{files.num()};
    for (std::uint32_t row{}; row < count; ++row) {
        ASSIGN_OR_RETURN(ranges[row], lex(diagnostics_, sources_, tokens, sources[row]));
    }

    return {};
}

auto Compiler::parse(compilation_files::View const& files, Tokens& tokens, Forms& forms)
    -> DiagnosticId {
    using Result = DiagnosticId;

    auto const ranges{files.tokens()};
    auto const roots{files.roots()};
    auto const count{files.num()};
    for (std::uint32_t row{}; row < count; ++row) {
        Parser parser{diagnostics_, strings_, tokens, forms, ranges[row]};
        ASSIGN_OR_RETURN(roots[row], parser.parse());
    }

    return {};
}

auto Compiler::evaluate(compilation_files::View const& files,
                        Tokens const& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        SchemaAnalyzer& analysis) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const names{files.names()};
    auto const sources{files.sources()};
    auto const roots{files.roots()};
    auto const exports{files.exports()};
    auto const states{files.states()};
    auto const count{files.num()};
    std::vector<BindingId> exported;
    std::string chain;

    auto visit = [&](auto&& self, std::uint32_t row) -> DiagnosticId {
        if (states[row] == DefinitionState::resolved) {
            return {};
        }

        states[row] = DefinitionState::resolving;
        auto const prefix{chain.size()};
        chain += strings_.view(names[row]);
        chain += " -> ";

        auto const file{sources[row]};
        auto const range{roots[row]};
        std::vector<lispb::FormId> body;
        std::vector<lispb::FormId> export_names;

        // Expanding a provider can invalidate the current file's form spans.
        for (std::uint32_t i{}; i < range.count; ++i) {
            auto const form{forms.items(range)[i]};
            auto kind{forms.head_keyword(tokens, form)};
            if (kind == LanguageKeyword::export_names) {
                export_names.append_range(forms.children(form).subspan(1));
            } else if (kind == LanguageKeyword::import_names) {
                if (forms.children(form).size() < 3) {
                    return diagnostics_.add<DiagnosticKind::expected_import_module_name>(
                        forms.token_span(tokens, form));
                }

                auto const module{forms.child(form, 1)};
                auto provider_name{
                    forms.text_id(diagnostics_, sources_, tokens, module, "import module")};
                RETURN_IF_ERROR(provider_name);

                auto const provider{std::ranges::find(names, *provider_name)};
                if (provider == names.end()) {
                    return diagnostics_.add<DiagnosticKind::unknown_lispb_module>(
                        forms.token_span(tokens, module), strings_.view(*provider_name));
                }

                auto const index{static_cast<std::uint32_t>(provider - names.begin())};
                if (states[index] == DefinitionState::resolving) {
                    return diagnostics_.add<DiagnosticKind::module_cycle>(
                        forms.token_span(tokens, module), chain, strings_.view(*provider_name));
                }

                RETURN_IF_ERROR(self(self, index));
                auto const bindings{exports[index]};
                auto const available{std::span{exported}.subspan(bindings.offset, bindings.count)};

                for (auto requested : forms.children(form).subspan(2)) {
                    auto name_result{
                        forms.identifier(diagnostics_, sources_, tokens, requested, "import name")};
                    RETURN_IF_ERROR(name_result);
                    auto name{*name_result};

                    auto found{std::ranges::find_if(
                        available, [&](auto id) { return evaluator.binding(id).name == name; })};
                    if (found == available.end()) {
                        return diagnostics_.add<DiagnosticKind::module_does_not_export>(
                            forms.token_span(tokens, requested),
                            strings_.view(*provider_name),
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

        exports[row] = {start, static_cast<std::uint32_t>(exported.size()) - start};
        states[row] = DefinitionState::resolved;
        chain.resize(prefix);
        return {};
    };

    for (std::uint32_t row{}; row < count; ++row) {
        RETURN_IF_ERROR(visit(visit, row));
    }

    return {};
}

void Compiler::reset_compilation() {
    diagnostics_.clear();
    expansions_.clear();
    sources_.clear();
}

auto Compiler::compile(std::span<std::filesystem::path const> sources,
                       std::filesystem::path const& path_base,
                       std::filesystem::path const& documentation_path,
                       std::span<std::string_view const> documentation_roots)
    -> ErrorOr<Compilation> {
    using Result = ErrorOr<Compilation>;
    reset_compilation();

    CompilationFiles storage;
    storage.set_num(static_cast<std::uint32_t>(sources.size()));
    auto const files{storage.view().resolve()};
    RETURN_IF_ERROR(load_files(files, sources, path_base));

    Tokens tokens;
    RETURN_IF_ERROR(scan(files, tokens));

    Forms forms;
    RETURN_IF_ERROR(parse(files, tokens, forms));

    TypeGraph graph;
    SemanticModel semantic;
    cpp::Requests requests;
    Evaluator evaluator{diagnostics_, sources_, tokens, forms, expansions_};
    SchemaAnalyzer analysis{
        diagnostics_, sources_, tokens, forms, evaluator, graph, semantic, requests};
    RETURN_IF_ERROR(evaluate(files, tokens, forms, evaluator, analysis));

    StringId constructors_path{};
    RETURN_IF_ERROR(analysis.analyze(constructors_path));

    cpp::CppTypes types{strings_};
    auto output{
        detail::resolve_cpp_export(diagnostics_, graph, semantic, std::move(requests), types)};
    RETURN_IF_ERROR(output);

    cpp::CppIR ir{strings_, types};
    cpp::ModuleLowerer lowerer{diagnostics_, ir, graph, semantic};
    auto const modules{lowerer.lower_modules(std::move(*output))};
    RETURN_IF_ERROR(modules);

    cpp::ModuleRenderer renderer{diagnostics_, ir};
    auto rendered{renderer.render_modules(*modules)};
    RETURN_IF_ERROR(rendered);

    Compilation compilation;
    cpp::FileFormatter formatter{diagnostics_, path_base};
    RETURN_IF_ERROR(formatter.format_files(*rendered));

    collect_cpp_artifacts(compilation, *rendered);
    RETURN_IF_ERROR(
        generate_constructors(diagnostics_, compilation, graph, semantic, constructors_path));
    RETURN_IF_ERROR(generate_documentation(
        diagnostics_, compilation, graph, semantic, documentation_path, documentation_roots));

    return ok<Result>(std::move(compilation));
}
}
