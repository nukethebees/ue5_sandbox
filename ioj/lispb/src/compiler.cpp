#include <lispb/compiler.h>

#include "interpreter.h"
#include "s7_exports.h"
#include "type_layouts.h"
#include "validation.h"
#include <ioj/file_manager.h>
#include <ioj/linear_set.h>
#include <ioj/paths.h>
#include <ioj/strings.h>

#include <lispb/compilation_modules.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/forms.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/lexer.h>
#include <lispb/macro_evaluator.h>
#include <lispb/module_lookups.h>
#include <lispb/output_files.h>
#include <lispb/parser.h>
#include <lispb/path_utils.h>
#include <lispb/sources.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace lispb {

auto Compiler::load_modules(std::span<StringId> module_names,
                            std::span<std::string_view const> paths,
                            std::string_view path_base) -> DiagnosticId {
    ioj::FileManager files;
    ioj::FrameArray<char> joined;
    ioj::FrameArray<char> resolved;
    auto const module_count{paths.size()};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        auto const path{paths[module_index]};
        auto const rooted{path.starts_with('/') || path.starts_with('\\') ||
                          (path.size() > 1 && path[1] == ':')};
        auto const absolute{ioj::absolute_path(
            rooted ? path : ioj::paths::join(path_base, path, joined), resolved)};
        if (!absolute) {
            return diagnostics_.add<DiagnosticKind::CannotResolvePath>(
                {}, path, std::format("Windows error {}", absolute.error().code));
        }

        auto const id{files.register_path(*absolute)};
        auto const name{ioj::paths::filename(files.path(id))};
        auto const module_name{
            strings_.intern(name.substr(0, name.size() - path_extension(name).size()))};
        if (std::ranges::contains(module_names.first(module_index), module_name)) {
            return diagnostics_.add<DiagnosticKind::DuplicateModule>({},
                                                                     strings_.view(module_name));
        }

        auto file{sources_.load(diagnostics_, files, id, path_base)};
        if (!file) {
            return diagnostics_.add_context<DiagnosticKind::CannotLoadModule>(
                {}, file.error(), strings_.view(module_name));
        }

        ModuleId const module{*file};
        module_names[module.value] = module_name;
    }

    return {};
}

auto Compiler::process_imports(Forms const& forms,
                               std::span<FormSpan> root_form_spans,
                               std::span<StringId const> module_names,
                               ModuleLookups& module_lookups) -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto& root_form_span : root_form_spans) {
        module_lookups.begin_module();
        for (auto root : forms.ids(root_form_span)) {
            if (forms.head_keyword(root) != LanguageKeyword::ImportNames) {
                break;
            }

            auto const children{forms.children(root)};
            if (children.size() < 3) {
                return diagnostics_.add<DiagnosticKind::ExpectedImportModuleName>(
                    forms.token_span(root));
            }

            auto module_name{forms.text_id(diagnostics_, children[1], "import module")};
            RETURN_IF_ERROR(module_name);

            auto const provider_it{std::ranges::find(module_names, *module_name)};
            if (provider_it == module_names.end()) {
                return diagnostics_.add<DiagnosticKind::UnknownLispbModule>(
                    forms.token_span(children[1]), *module_name);
            }

            ModuleId const provider{static_cast<std::uint32_t>(provider_it - module_names.begin())};
            for (auto requested : children.subspan(2)) {
                RETURN_IF_ERROR(forms.text_id(diagnostics_, requested, "import name"));
                module_lookups.add_import(provider, forms.token(requested));
            }

            ++root_form_span.offset;
            --root_form_span.count;
        }
    }

    return {};
}

auto Compiler::compile(std::span<std::string_view const> sources, std::string_view path_base)
    -> ErrorOr<OutputFiles> {
    using Result = ErrorOr<OutputFiles>;

    diagnostics_.clear();
    expansions_.clear();
    sources_.clear();

    assert(sources.size() <= std::numeric_limits<std::uint32_t>::max());
    auto const module_count{static_cast<std::uint32_t>(sources.size())};
    CompilationModules storage;
    storage.reserve(module_count);
    storage.unchecked_add_uninitialised(module_count);

    std::span const module_names{storage.module_names(), module_count};
    RETURN_IF_ERROR(load_modules(module_names, sources, path_base));

    Tokens tokens;
    std::span const token_spans{storage.token_spans(), module_count};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        ASSIGN_OR_RETURN(token_spans[module_index],
                         lex(diagnostics_, strings_, sources_, tokens, SourceFileId{module_index}));
    }

    Forms forms{tokens};
    std::span const root_form_spans{storage.root_form_spans(), module_count};
    for (std::uint32_t module_index{}; module_index < module_count; ++module_index) {
        Parser parser{diagnostics_, strings_, tokens, forms, token_spans[module_index]};
        ASSIGN_OR_RETURN(root_form_spans[module_index], parser.parse());
    }

    ModuleLookups module_lookups;
    RETURN_IF_ERROR(process_imports(forms, root_form_spans, module_names, module_lookups));
    RETURN_IF_ERROR(
        module_lookups.register_symbols(diagnostics_, tokens, forms, root_form_spans, true));

    RETURN_IF_ERROR((MacroEvaluator{diagnostics_, tokens, forms, expansions_}.expand(
        root_form_spans, module_lookups)));

    RETURN_IF_ERROR(
        module_lookups.register_symbols(diagnostics_, tokens, forms, root_form_spans, false));
    RETURN_IF_ERROR(module_lookups.check_imports(diagnostics_, tokens, module_names));

    Interpreter interpreter{diagnostics_, strings_, tokens, forms, module_lookups};
    RETURN_IF_ERROR(interpreter.run(root_form_spans));

    cpp::CppTypes types{strings_};
    TypeLayouts layouts;
    auto output{detail::resolve_cpp_export(diagnostics_,
                                           strings_,
                                           interpreter.graph,
                                           std::move(interpreter.requests),
                                           types,
                                           layouts)};
    RETURN_IF_ERROR(output);

    cpp::CppIR ir{strings_, types};
    cpp::ModuleLowerer lowerer{diagnostics_, ir, interpreter.graph};
    auto const headers{lowerer.lower_modules(
        std::move(*output), std::move(layouts), interpreter.exports, interpreter.constants())};
    RETURN_IF_ERROR(headers);

    cpp::ModuleRenderer renderer{diagnostics_, ir};
    auto rendered{renderer.render_files(*headers)};
    RETURN_IF_ERROR(rendered);

    cpp::FileFormatter formatter{diagnostics_};
    RETURN_IF_ERROR(formatter.format_files(*rendered, path_base));

    ioj::LinearSet<StringId> tags;
    tags.reserve(interpreter.exports.types.size());

    auto const constructor_count{interpreter.exports.constructor_paths.size()};
    for (std::uint32_t row{}; row < constructor_count; ++row) {
        auto constructors{scheme_constructors(diagnostics_,
                                              strings_,
                                              interpreter.graph,
                                              interpreter.exports,
                                              interpreter.exports.constructor_ranges[row],
                                              tags)};
        RETURN_IF_ERROR(constructors);

        auto const path{strings_.view(interpreter.exports.constructor_paths[row])};
        rendered->paths.push_back(rendered->files.register_path(path));
        rendered->contents.push_back(std::move(*constructors));
    }

    return rendered;
}
}
