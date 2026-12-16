#include <lispb/project_loader.h>

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/project.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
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
class ProjectAnalyzer {
  public:
    explicit ProjectAnalyzer(lispb::Syntax& syntax);
    auto analyze(Evaluator& evaluator,
                 lispb::SourceFileId file,
                 lispb::HandleRange forms,
                 std::filesystem::path const& project_path) -> Project;
  private:
    auto names(lispb::FormId form, std::string_view purpose) -> std::vector<StringId>;
    auto output_path(lispb::FormId form, std::string_view purpose) -> std::filesystem::path;
    lispb::Syntax& syntax_;
};
using P = lispb::LanguageKeyword;

ProjectAnalyzer::ProjectAnalyzer(lispb::Syntax& syntax)
    : syntax_{syntax} {}

auto ProjectAnalyzer::names(FormId const form, std::string_view const purpose)
    -> std::vector<StringId> {
    if (!syntax_.is_list(form)) {
        syntax_.fail(form, std::format("{} must be a list", purpose));
    }
    std::vector<StringId> result;
    for (auto const child : syntax_.children(form)) {
        result.push_back(syntax_.identifier(child, purpose));
    }
    return result;
}
auto ProjectAnalyzer::output_path(FormId form, std::string_view purpose) -> std::filesystem::path {
    auto const base{syntax_.head_keyword(form)};
    if (!syntax_.is_list(form) || syntax_.children(form).size() != 2 || base != P::project_path) {
        syntax_.fail(form, std::format("{} must be (project-path ...)", purpose));
    }
    auto const path_id{syntax_.text_id(syntax_.child(form, 1), purpose)};
    auto const value{std::filesystem::path{syntax_.strings().view(path_id)}};
    if (value.is_absolute() || value.has_root_path()) {
        syntax_.fail(syntax_.child(form, 1), std::format("{} must be relative", purpose));
    }
    return value;
}

auto ProjectAnalyzer::analyze(Evaluator& evaluator,
                              lispb::SourceFileId file,
                              lispb::HandleRange forms,
                              std::filesystem::path const& project_path) -> Project {
    if (forms.count != 1 ||
        syntax_.head_keyword(syntax_.forms(forms).front()) != LanguageKeyword::project) {
        auto const span{(forms.count == 0) ? SourceSpan{.file = file}
                                           : syntax_.token_span(syntax_.forms(forms).front())};
        syntax_.fail(span, "project must contain exactly one 'lispb-project' form");
    }

    Fields const project_fields{syntax_, syntax_.forms(forms).front(), LanguageKeyword::project, 0};
    project_fields.validate(is_project_properties, is_project_declarations);
    auto const version{project_fields.required(P::language_version)};
    if (evaluator.integer(syntax_, version, "language version") != SignedMagnitude{2}) {
        syntax_.fail(version, "unsupported Lispb language version; expected 2");
    }

    Project project{syntax_.strings()};
    project.root = (project_path.parent_path() /
                    syntax_.text(project_fields.required(P::project_root), "project root"))
                       .lexically_normal();
    std::optional<DiagnosticId> first_error;
    for (auto const declaration : project_fields.declarations()) {
        try {
            Fields const fields{syntax_, declaration, LanguageKeyword::module_, 2};
            fields.validate(is_project_module_properties);
            auto const path{syntax_.text(fields.positional(1), "module source")};
            auto const module_name{syntax_.identifier(fields.positional(0), "module name")};
            auto source{std::filesystem::weakly_canonical(project.root / path)};
            StringId registry_name{};
            std::filesystem::path destination{"."};
            std::vector<StringId> dependencies;
            if (auto imports{fields.optional(P::imports)}) {
                dependencies = names(*imports, "module imports");
            }
            if (auto registry{fields.optional(P::types)}) {
                registry_name = syntax_.identifier(*registry, "type registry module");
                dependencies.push_back(registry_name);
            }
            if (auto output{fields.optional(P::output_root)}) {
                destination = output_path(*output, "output root");
            }
            auto const target{project.append(
                module_name, std::move(source), registry_name, destination, dependencies)};
            if (auto const artifact{fields.optional(P::artifact)}) {

                if (!syntax_.is_list(*artifact) || syntax_.children(*artifact).size() != 2) {
                    syntax_.fail(*artifact,
                                 "Expected a documentation path and a list of root record tags");
                }
                auto const parts{syntax_.children(*artifact)};
                auto roots{names(parts[1], "root record tags")};
                lispb::HandleRange range{
                    static_cast<std::uint32_t>(project.documentation_roots.size()),
                    static_cast<std::uint32_t>(roots.size())};
                project.documentation.add(
                    target, syntax_.text_id(parts[0], "documentation path"), range);
                project.documentation_roots.append_range(roots);
            }
        } catch (std::invalid_argument const& error) {
            syntax_.fail(declaration, error.what());
        } catch (lispb::SourceError const& error) {
            if (!first_error) {
                first_error = error.diagnostic();
            }
        }
    }
    if (first_error) {
        throw lispb::SourceError{syntax_.sources().diagnostics(), syntax_.sources(), *first_error};
    }

    try {
        project.resolve();
    } catch (std::invalid_argument const& error) {
        syntax_.fail(syntax_.forms(forms).front(), error.what());
    }
    return project;
}

}

auto load_project(Sources& sources, std::filesystem::path const& path) -> Project {
    auto const project_path{std::filesystem::absolute(path).lexically_normal()};
    auto const file{sources.load(project_path)};
    Tokens tokens;
    Syntax syntax{sources, tokens};
    Evaluator evaluator;
    auto const forms{expand_source(syntax, evaluator, file)};
    return ProjectAnalyzer{syntax}.analyze(evaluator, file, forms, project_path);
}
}
