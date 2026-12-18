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
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <utility>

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

auto Compiler::resolve_imports(compilation_files::View const& files,
                               Tokens const& tokens,
                               Forms const& forms,
                               Evaluator& evaluator) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const names{files.names()};
    auto const sources{files.sources()};
    auto const roots{files.roots()};

    auto const spelling = [&](FormId id) { return tokens.text_id(forms.token(id)); };
    auto const exports = [&](std::size_t row, StringId name) {
        for (auto form : forms.items(roots[row])) {
            if (forms.head_keyword(tokens, form) == LanguageKeyword::export_names &&
                std::ranges::contains(forms.children(form).subspan(1), name, spelling)) {
                return true;
            }
        }

        return false;
    };

    auto const count{files.num()};
    for (std::uint32_t row{}; row < count; ++row) {
        for (auto form : forms.items(roots[row])) {
            if (forms.head_keyword(tokens, form) != LanguageKeyword::import_names) {
                continue;
            }

            auto const items{forms.children(form)};
            if (items.size() < 3) {
                return diagnostics_.add<DiagnosticKind::expected_import_module_name>(
                    forms.token_span(tokens, form));
            }

            auto module{forms.text_id(diagnostics_, sources_, tokens, items[1], "import module")};
            RETURN_IF_ERROR(module);

            auto const provider{std::ranges::find(names, *module)};
            if (provider == names.end()) {
                return diagnostics_.add<DiagnosticKind::unknown_lispb_module>(
                    forms.token_span(tokens, items[1]), strings_.view(*module));
            }

            auto const index{static_cast<std::size_t>(provider - names.begin())};
            auto const source{sources[index]};
            for (auto requested : items.subspan(2)) {
                auto name{
                    forms.identifier(diagnostics_, sources_, tokens, requested, "import name")};
                RETURN_IF_ERROR(name);

                if (!exports(index, *name)) {
                    return diagnostics_.add<DiagnosticKind::module_does_not_export>(
                        forms.token_span(tokens, requested),
                        strings_.view(*module),
                        strings_.view(*name));
                }

                auto const id{evaluator.lookup(source, *name)};
                if (id && evaluator.binding(*id).source == source) {
                    RETURN_IF_ERROR(evaluator.import(sources[row], *id, requested));
                }
            }
        }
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

    Evaluator evaluator{diagnostics_, sources_, tokens, forms, expansions_};
    RETURN_IF_ERROR(evaluator.bind_definitions(files.roots()));
    RETURN_IF_ERROR(resolve_imports(files, tokens, forms, evaluator));
    RETURN_IF_ERROR(evaluator.evaluate_definitions());
    RETURN_IF_ERROR(evaluator.expand_macros(files.roots()));

    TypeGraph graph;
    SemanticModel semantic;
    cpp::Requests requests;
    SchemaAnalyzer analysis{
        diagnostics_, sources_, tokens, forms, evaluator, graph, semantic, requests};
    RETURN_IF_ERROR(analysis.bind_declarations(files.sources(), files.roots()));
    RETURN_IF_ERROR(resolve_imports(files, tokens, forms, evaluator));
    RETURN_IF_ERROR(evaluator.validate_exports(files.roots()));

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
