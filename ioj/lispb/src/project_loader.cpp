#include <lispb/project_loader.h>

#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/project.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>

#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {

namespace {
using P = lispb::LanguageKeyword;

auto names(Sources const& sources,
           Tokens const& tokens,
           Forms const& forms,
           FormId const form,
           std::string_view const purpose) -> std::vector<StringId> {
    if (!forms.is_list(tokens, form)) {
        forms.fail(sources, tokens, form, std::format("{} must be a list", purpose));
    }
    std::vector<StringId> result;
    for (auto const child : forms.children(form)) {
        result.push_back(forms.identifier(sources, tokens, child, purpose));
    }
    return result;
}
auto output_path(Sources const& sources,
                 Tokens const& tokens,
                 Forms const& forms,
                 FormId form,
                 std::string_view purpose) -> std::filesystem::path {
    auto const base{forms.head_keyword(tokens, form)};
    if (!forms.is_list(tokens, form) || forms.children(form).size() != 2 ||
        base != P::project_path) {
        forms.fail(sources, tokens, form, std::format("{} must be (project-path ...)", purpose));
    }
    auto const path_id{forms.text_id(sources, tokens, forms.child(form, 1), purpose)};
    auto const value{std::filesystem::path{sources.strings().view(path_id)}};
    if (value.is_absolute() || value.has_root_path()) {
        forms.fail(
            sources, tokens, forms.child(form, 1), std::format("{} must be relative", purpose));
    }
    return value;
}

auto analyze_project(Sources& sources,
                     Tokens& tokens,
                     Forms& forms,
                     Evaluator& evaluator,
                     lispb::SourceFileId file,
                     lispb::HandleRange roots,
                     std::filesystem::path const& project_path) -> Project {
    if (roots.count != 1 ||
        forms.head_keyword(tokens, forms.items(roots).front()) != LanguageKeyword::project) {
        auto const span{(roots.count == 0) ? SourceSpan{.file = file}
                                           : forms.token_span(tokens, forms.items(roots).front())};
        sources.diagnostics().fail(
            sources, span, "project must contain exactly one 'lispb-project' form");
    }

    auto const root{forms.items(roots).front()};
    Fields const project_fields{sources, tokens, forms, root, LanguageKeyword::project, 0};
    project_fields.validate(sources, tokens, forms, is_project_properties, is_project_declarations);
    auto const version{project_fields.required(sources, tokens, forms, P::language_version)};
    if (evaluator.integer(sources, tokens, forms, version, "language version") !=
        SignedMagnitude{2}) {
        forms.fail(sources, tokens, version, "unsupported Lispb language version; expected 2");
    }

    Project project{sources.strings()};
    project.root = (project_path.parent_path() /
                    forms.text(sources,
                               tokens,
                               project_fields.required(sources, tokens, forms, P::project_root),
                               "project root"))
                       .lexically_normal();
    std::optional<DiagnosticId> first_error;
    for (auto const declaration : project_fields.declarations()) {
        try {
            Fields const fields{sources, tokens, forms, declaration, LanguageKeyword::module_, 2};
            fields.validate(sources, tokens, forms, is_project_module_properties);
            auto const path{
                forms.text(sources, tokens, fields.positional(forms, 1), "module source")};
            auto const module_name{
                forms.identifier(sources, tokens, fields.positional(forms, 0), "module name")};
            auto source{std::filesystem::weakly_canonical(project.root / path)};
            StringId registry_name{};
            std::filesystem::path destination{"."};
            std::vector<StringId> dependencies;
            if (auto imports{fields.optional(tokens, forms, P::imports)}) {
                dependencies = names(sources, tokens, forms, *imports, "module imports");
            }
            if (auto registry{fields.optional(tokens, forms, P::types)}) {
                registry_name =
                    forms.identifier(sources, tokens, *registry, "type registry module");
                dependencies.push_back(registry_name);
            }
            if (auto output{fields.optional(tokens, forms, P::output_root)}) {
                destination = output_path(sources, tokens, forms, *output, "output root");
            }
            auto const target{project.append(
                module_name, std::move(source), registry_name, destination, dependencies)};
            if (auto const artifact{fields.optional(tokens, forms, P::artifact)}) {

                if (!forms.is_list(tokens, *artifact) || forms.children(*artifact).size() != 2) {
                    forms.fail(sources,
                               tokens,
                               *artifact,
                               "Expected a documentation path and a list of root record tags");
                }
                auto const parts{forms.children(*artifact)};
                auto record_names{names(sources, tokens, forms, parts[1], "root record tags")};
                lispb::HandleRange range{
                    static_cast<std::uint32_t>(project.documentation_roots.size()),
                    static_cast<std::uint32_t>(record_names.size())};
                project.documentation.add(
                    target, forms.text_id(sources, tokens, parts[0], "documentation path"), range);
                project.documentation_roots.append_range(record_names);
            }
        } catch (std::invalid_argument const& error) {
            forms.fail(sources, tokens, declaration, error.what());
        } catch (lispb::SourceError const& error) {
            if (!first_error) {
                first_error = error.diagnostic();
            }
        }
    }
    if (first_error) {
        throw lispb::SourceError{sources.diagnostics(), sources, *first_error};
    }

    try {
        project.resolve();
    } catch (std::invalid_argument const& error) {
        forms.fail(sources, tokens, root, error.what());
    }
    return project;
}

}

auto load_project(Sources& sources, std::filesystem::path const& path) -> Project {
    auto const project_path{std::filesystem::absolute(path).lexically_normal()};
    auto const file{sources.load(project_path)};
    Tokens tokens;
    Forms forms;
    Evaluator evaluator;
    auto const roots{expand_source(sources, tokens, forms, evaluator, file)};
    return analyze_project(sources, tokens, forms, evaluator, file, roots, project_path);
}
}
