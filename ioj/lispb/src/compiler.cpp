#include <lispb/compiler.h>

#include "cpp_requests.h"
#include "documentation.h"
#include "s7_export.h"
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
#include <lispb/lexer.h>
#include <lispb/parser.h>
#include <lispb/semantic_model.h>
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
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace lispb {

auto Compiler::load_files(std::span<StringId> names,
                          std::span<std::filesystem::path const> paths,
                          std::filesystem::path const& path_base) -> DiagnosticId {
    auto const count{paths.size()};
    for (std::uint32_t row{}; row < count; ++row) {
        auto const& path{paths[row]};
        auto const name{strings_.intern(path.stem().string())};
        if (std::ranges::contains(names.first(row), name)) {
            return diagnostics_.add<DiagnosticKind::duplicate_module>({}, strings_.view(name));
        }

        auto const full_path{(path_base / path).lexically_normal()};
        auto file{sources_.load(
            diagnostics_, full_path, full_path.lexically_relative(path_base).generic_string())};
        if (!file) {
            return diagnostics_.add_context<DiagnosticKind::cannot_load_module>(
                {}, file.error(), strings_.view(name));
        }

        names[file->value] = name;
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

    assert(sources.size() <= std::numeric_limits<std::uint32_t>::max());
    CompilationFiles storage;
    storage.set_num(static_cast<std::uint32_t>(sources.size()));
    auto const files{storage.view().resolve()};
    auto const count{files.num()};
    auto const names{files.names()};
    RETURN_IF_ERROR(load_files(names, sources, path_base));

    Tokens tokens;
    auto const ranges{files.tokens()};
    for (std::uint32_t row{}; row < count; ++row) {
        ASSIGN_OR_RETURN(ranges[row], lex(diagnostics_, sources_, tokens, SourceFileId{row}));
    }

    Forms forms;
    auto const roots{files.roots()};
    for (std::uint32_t row{}; row < count; ++row) {
        Parser parser{diagnostics_, strings_, tokens, forms, ranges[row]};
        ASSIGN_OR_RETURN(roots[row], parser.parse());
    }

    Evaluator evaluator{diagnostics_, sources_, tokens, forms, expansions_};
    RETURN_IF_ERROR(evaluator.bind_definitions(roots, names));
    RETURN_IF_ERROR(evaluator.evaluate_definitions());
    RETURN_IF_ERROR(evaluator.expand_macros(roots));

    TypeGraph graph;
    SemanticModel semantic;
    cpp::Requests requests;
    SchemaAnalyzer analysis{
        diagnostics_, sources_, tokens, forms, evaluator, graph, semantic, requests};
    for (std::uint32_t row{}; row < count; ++row) {
        RETURN_IF_ERROR(analysis.bind_file(SourceFileId{row}, forms.items(roots[row])));
    }

    RETURN_IF_ERROR(evaluator.check_imports(names));

    S7Exports exports;
    RETURN_IF_ERROR(analysis.analyze(exports));

    cpp::CppTypes types{strings_};
    auto output{
        detail::resolve_cpp_export(diagnostics_, graph, semantic, std::move(requests), types)};
    RETURN_IF_ERROR(output);

    cpp::CppIR ir{strings_, types};
    cpp::ModuleLowerer lowerer{diagnostics_, ir, graph, semantic};
    auto const headers{lowerer.lower_modules(std::move(*output), exports)};
    RETURN_IF_ERROR(headers);

    Compilation compilation;
    cpp::ModuleRenderer renderer{diagnostics_, ir};
    ASSIGN_OR_RETURN(compilation.artifacts, renderer.render_files(*headers));

    cpp::FileFormatter formatter{diagnostics_, path_base};
    RETURN_IF_ERROR(formatter.format_files(compilation.artifacts));

    if (exports.constructors_path.value) {
        auto constructors{scheme_constructors(diagnostics_, graph, exports)};
        RETURN_IF_ERROR(constructors);
        compilation.artifacts.push_back(
            {strings_.view(exports.constructors_path), std::move(*constructors)});
    }

    RETURN_IF_ERROR(generate_documentation(
        diagnostics_, compilation, graph, exports, documentation_path, documentation_roots));

    return ok<Result>(std::move(compilation));
}
}
