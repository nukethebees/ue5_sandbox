#include <lispb/project_loader.h>

#include <lispb/indices.h>
#include <lispb/path_base.h>
#include <lispb/project.h>
#include <lispb/project_property.h>
#include <lispb/rooted_path.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>

#include <filesystem>
#include <format>
#include <optional>
#include <set>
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
    auto analyze(lispb::SourceFileId file,
                 lispb::HandleRange forms,
                 std::filesystem::path const& project_path) -> Project;
  private:
    auto names(lispb::FormId form, std::string_view purpose) -> std::vector<StringId>;
    auto output_path(lispb::FormId form, std::string_view purpose) -> RootedPath;
    lispb::Syntax& syntax_;
};
using P = ProjectProperty;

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
auto ProjectAnalyzer::output_path(FormId form, std::string_view purpose) -> RootedPath {
    auto const base{try_parse_serialized_path_base(syntax_.head(form))};
    if (!syntax_.is_list(form) || syntax_.children(form).size() != 2 || !base) {
        syntax_.fail(form,
                     std::format("{} must be (project-path ...) or (build-path ...)", purpose));
    }
    auto const path_id{syntax_.text_id(syntax_.child(form, 1), purpose)};
    auto const value{std::filesystem::path{syntax_.strings().view(path_id)}};
    if (value.is_absolute() || value.has_root_path()) {
        syntax_.fail(syntax_.child(form, 1), std::format("{} must be relative", purpose));
    }
    return {*base, value};
}

auto ProjectAnalyzer::analyze(lispb::SourceFileId file,
                              lispb::HandleRange forms,
                              std::filesystem::path const& project_path) -> Project {
    if (forms.count != 1 ||
        syntax_.head_keyword(syntax_.forms(forms).front()) != LanguageKeyword::project) {
        auto const span{(forms.count == 0) ? SourceSpan{.file = file}
                                           : syntax_.token_span(syntax_.forms(forms).front())};
        syntax_.fail(span, "project must contain exactly one 'lispb-project' form");
    }

    Fields const project_fields{syntax_, syntax_.forms(forms).front(), "lispb-project", 0};
    project_fields.validate({P::language_version, P::project_root, P::unreal_project_root},
                            {"module"});
    auto const version{project_fields.required(P::language_version)};
    if (syntax_.evaluator().integer(version, "language version") != SignedMagnitude{2}) {
        syntax_.fail(version, "unsupported Lispb language version; expected 2");
    }

    Project project{syntax_.strings()};
    project.root = (project_path.parent_path() /
                    syntax_.text(project_fields.required(P::project_root), "project root"))
                       .lexically_normal();
    auto const unreal_root{project_fields.optional(P::unreal_project_root)};
    project.unreal_project_root =
        unreal_root
            ? (project.root / syntax_.text(*unreal_root, "Unreal project root")).lexically_normal()
            : project.root;

    std::optional<DiagnosticId> first_error;
    for (auto const declaration : project_fields.declarations()) {
        try {
            auto const head{syntax_.head(declaration)};
            Fields const fields{syntax_, declaration, head, 2};
            fields.validate(
                {P::types, P::imports, P::output_root, P::artifact, P::material_artifacts});
            auto const path{syntax_.text(fields.positional(1), "module source")};
            auto const module_name{syntax_.identifier(fields.positional(0), "module name")};
            auto source{std::filesystem::weakly_canonical(project.root / path)};
            StringId registry_name{};
            RootedPath destination{PathBase::project, "."};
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
            if (auto outputs{fields.optional(P::material_artifacts)}) {
                if (!syntax_.is_list(*outputs)) {
                    syntax_.fail(*outputs, "expected a list of material outputs");
                }
                std::set<StringId> names;
                for (auto entry : syntax_.children(*outputs)) {
                    if (syntax_.children(entry).size() != 2) {
                        syntax_.fail(entry, "expected (material-name artifact-path)");
                    }
                    auto const name{syntax_.identifier(syntax_.child(entry, 0), "material name")};
                    if (!names.insert(name).second) {
                        syntax_.fail(entry, "duplicate material output setting");
                    }
                    project.material_outputs.add(
                        target, name, syntax_.text_id(syntax_.child(entry, 1), "artifact path"));
                }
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

auto load_project(Syntax& syntax, std::filesystem::path const& path) -> Project {
    auto const project_path{std::filesystem::absolute(path).lexically_normal()};
    auto const file{syntax.sources().load(project_path)};
    auto const forms{expand_source(syntax, file)};
    auto project{ProjectAnalyzer{syntax}.analyze(file, forms, project_path)};
    project.dependencies.push_back(project_path);
    return project;
}
}
