#include <lispb/compiler.h>

#include "cpp_requests.h"
#include "interpreter.h"
#include "s7_export.h"
#include "semantic_analysis.h"
#include "validation.h"

#include <lispb/compilation_modules.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/evaluator.h>
#include <lispb/exprs.h>
#include <lispb/forms.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/lexer.h>
#include <lispb/macro_evaluator.h>
#include <lispb/module_lookups.h>
#include <lispb/output_files.h>
#include <lispb/parser.h>
#include <lispb/semantic_range.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <set>
#include <span>
#include <string>
#include <utility>

namespace lispb {

auto Compiler::load_modules(std::span<StringId> module_names,
                            std::span<std::filesystem::path const> paths,
                            std::filesystem::path const& path_base) -> DiagnosticId {
    auto const module_count{paths.size()};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        auto const& path{paths[module_index]};
        auto const module_name{strings_.intern(path.stem().string())};
        if (std::ranges::contains(module_names.first(module_index), module_name)) {
            return diagnostics_.add<DiagnosticKind::DuplicateModule>({},
                                                                     strings_.view(module_name));
        }

        auto const full_path{(path_base / path).lexically_normal()};
        auto file{sources_.load(
            diagnostics_, full_path, full_path.lexically_relative(path_base).generic_string())};
        if (!file) {
            return diagnostics_.add_context<DiagnosticKind::CannotLoadModule>(
                {}, file.error(), strings_.view(module_name));
        }

        ModuleId const module{*file};
        module_names[module.value] = module_name;
    }

    return {};
}

auto Compiler::process_imports(Tokens const& tokens,
                               Forms const& forms,
                               std::span<FormSpan> root_form_spans,
                               std::span<StringId const> module_names,
                               ModuleLookups& module_lookups) -> DiagnosticId {
    using Result = DiagnosticId;

    module_lookups.module_import_spans.reserve(root_form_spans.size());
    for (auto& root_form_span : root_form_spans) {
        auto const start{module_lookups.import_providers.size()};
        for (auto root : forms.ids(root_form_span)) {
            if (forms.head_keyword(tokens, root) != LanguageKeyword::ImportNames) {
                break;
            }

            auto const children{forms.children(root)};
            if (children.size() < 3) {
                return diagnostics_.add<DiagnosticKind::ExpectedImportModuleName>(
                    forms.token_span(tokens, root));
            }

            auto module_name{forms.text_id(diagnostics_, tokens, children[1], "import module")};
            RETURN_IF_ERROR(module_name);

            auto const provider_it{std::ranges::find(module_names, *module_name)};
            if (provider_it == module_names.end()) {
                return diagnostics_.add<DiagnosticKind::UnknownLispbModule>(
                    forms.token_span(tokens, children[1]), sources_.strings().view(*module_name));
            }

            ModuleId const provider{static_cast<std::uint32_t>(provider_it - module_names.begin())};
            for (auto requested : children.subspan(2)) {
                RETURN_IF_ERROR(
                    forms.identifier(diagnostics_, sources_, tokens, requested, "import name"));
                module_lookups.import_providers.push_back(provider);
                module_lookups.import_name_tokens.push_back(forms.token(requested));
            }

            ++root_form_span.offset;
            --root_form_span.count;
        }

        module_lookups.module_import_spans.push_back(
            declaration_range(start, module_lookups.import_providers.size()));
    }

    return {};
}

void Compiler::reset_compilation() {
    diagnostics_.clear();
    expansions_.clear();
    sources_.clear();
}

auto Compiler::compile(std::span<std::filesystem::path const> sources,
                       std::filesystem::path const& path_base) -> ErrorOr<OutputFiles> {
    using Result = ErrorOr<OutputFiles>;
    reset_compilation();

    assert(sources.size() <= std::numeric_limits<std::uint32_t>::max());
    CompilationModules storage;
    storage.set_num(static_cast<std::uint32_t>(sources.size()));
    auto const modules{storage.view().resolve()};
    auto const module_count{modules.num()};
    auto const module_names{modules.module_names()};
    RETURN_IF_ERROR(load_modules(module_names, sources, path_base));

    Tokens tokens;
    auto const token_spans{modules.token_spans()};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        ASSIGN_OR_RETURN(token_spans[module_index],
                         lex(diagnostics_, sources_, tokens, SourceFileId{module_index}));
    }

    Forms forms;
    auto const root_form_spans{modules.root_form_spans()};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        Parser parser{diagnostics_, strings_, tokens, forms, token_spans[module_index]};
        ASSIGN_OR_RETURN(root_form_spans[module_index], parser.parse());
    }

    ModuleLookups module_lookups;
    RETURN_IF_ERROR(process_imports(tokens, forms, root_form_spans, module_names, module_lookups));

    RETURN_IF_ERROR((MacroEvaluator{diagnostics_, sources_, tokens, forms, expansions_}.expand(
        root_form_spans, module_lookups)));

    Exprs exprs{};
    exprs.add_macros(module_lookups);

    Evaluator evaluator{diagnostics_, tokens, forms, module_lookups};
    TypeGraph graph;
    cpp::Requests requests;
    SemanticAnalyzer semantic_analyser{
        diagnostics_, sources_, tokens, forms, module_lookups, evaluator, graph, requests};
    [[maybe_unused]] Interpreter interpreter{exprs, semantic_analyser};

    RETURN_IF_ERROR(semantic_analyser.bind_definitions(root_form_spans, module_lookups));
    RETURN_IF_ERROR(evaluator.evaluate_definitions());

    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        RETURN_IF_ERROR(semantic_analyser.bind_module(
            ModuleId{module_index}, forms.ids(root_form_spans[module_index]), module_lookups));
    }

    RETURN_IF_ERROR(module_lookups.check_imports(diagnostics_, tokens, module_names));

    S7Exports exports;
    RETURN_IF_ERROR(semantic_analyser.analyze(root_form_spans, exports, exprs));

    cpp::CppTypes types{strings_};
    auto output{detail::resolve_cpp_export(diagnostics_, graph, std::move(requests), types)};
    RETURN_IF_ERROR(output);

    cpp::CppIR ir{strings_, types};
    cpp::ModuleLowerer lowerer{diagnostics_, ir, graph};
    auto const headers{lowerer.lower_modules(std::move(*output), exports)};
    RETURN_IF_ERROR(headers);

    cpp::ModuleRenderer renderer{diagnostics_, ir};
    auto rendered{renderer.render_files(*headers)};
    RETURN_IF_ERROR(rendered);

    cpp::FileFormatter formatter{diagnostics_, path_base};
    RETURN_IF_ERROR(formatter.format_files(*rendered));

    std::set<StringId> tags;
    auto const constructor_count{exports.constructor_paths.size()};
    for (std::uint32_t row{}; row < constructor_count; ++row) {
        auto constructors{scheme_constructors(
            diagnostics_, graph, exports, exports.constructor_ranges[row], tags)};
        RETURN_IF_ERROR(constructors);

        rendered->paths.emplace_back(strings_.view(exports.constructor_paths[row]));
        rendered->contents.push_back(std::move(*constructors));
    }

    return rendered;
}
}
