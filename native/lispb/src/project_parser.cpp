#include "project_parser.h"

#include <codegen/sexpr/fields.h>
#include <codegen/sexpr/source_error.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <lispb/path_base.h>
#include <lispb/project.h>
#include <lispb/project_property.h>
#include <lispb/strings.h>

#include <format>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>

namespace lispb {
namespace sexpr = codegen::sexpr;
using codegen::sexpr::Fields;
using codegen::sexpr::FormId;
using codegen::sexpr::SourceSpan;
using P = ProjectProperty;

ProjectParser::ProjectParser(codegen::sexpr::Syntax& syntax)
    : syntax_{syntax}
    , parser_{syntax} {}

auto ProjectParser::names(FormId const form, std::string_view const purpose)
    -> std::vector<StringId> {
    if (!syntax_.is_list(form)) {
        parser_.fail(form, std::format("{} must be a list", purpose));
    }
    std::vector<StringId> result;
    for (auto const child : syntax_.children(form)) {
        result.push_back(parser_.identifier(child, purpose));
    }
    return result;
}
auto ProjectParser::output_path(FormId form, std::string_view purpose) -> RootedPath {
    auto const base{try_parse_serialized_path_base(syntax_.head(form))};
    if (!syntax_.is_list(form) || syntax_.children(form).size() != 2 || !base) {
        parser_.fail(form,
                     std::format("{} must be (project-path ...) or (build-path ...)", purpose));
    }
    auto const path_id{parser_.text_id(syntax_.child(form, 1), purpose)};
    auto const value{std::filesystem::path{syntax_.strings().view(path_id)}};
    if (value.is_absolute() || value.has_root_path()) {
        parser_.fail(syntax_.child(form, 1), std::format("{} must be relative", purpose));
    }
    return {*base, value};
}

auto ProjectParser::parse(codegen::sexpr::SourceFileId file,
                          codegen::sexpr::HandleRange forms,
                          std::filesystem::path const& project_path) -> Project {
    if (forms.count != 1 || syntax_.head(syntax_.forms(forms).front()) != "lispb-project") {
        auto const span{(forms.count == 0) ? SourceSpan{.file = file}
                                           : syntax_.token_span(syntax_.forms(forms).front())};
        parser_.fail(span, "project must contain exactly one 'lispb-project' form");
    }

    Fields const project_fields{parser_, syntax_.forms(forms).front(), "lispb-project", 0};
    project_fields.validate({P::language_version, P::project_root, P::unreal_project_root},
                            {"module"});
    if (parser_.text(project_fields.required(P::language_version), "language version") != "2") {
        parser_.fail(project_fields.required(P::language_version),
                     "unsupported Lispb language version; expected 2");
    }

    Project project{syntax_.strings()};
    project.root = (project_path.parent_path() /
                    parser_.text(project_fields.required(P::project_root), "project root"))
                       .lexically_normal();
    auto const unreal_root{project_fields.optional(P::unreal_project_root)};
    project.unreal_project_root =
        unreal_root
            ? (project.root / parser_.text(*unreal_root, "Unreal project root")).lexically_normal()
            : project.root;

    std::optional<DiagnosticId> first_error;
    for (auto const declaration : project_fields.declarations()) {
        try {
            auto const head{syntax_.head(declaration)};
            Fields const fields{parser_, declaration, head, 2};
            fields.validate(
                {P::types, P::imports, P::output_root, P::artifact, P::material_artifacts});
            auto const path{parser_.text(fields.positional(1), "module source")};
            auto const module_name{parser_.identifier(fields.positional(0), "module name")};
            auto source{std::filesystem::weakly_canonical(project.root / path)};
            StringId registry_name{};
            RootedPath destination{PathBase::project, "."};
            std::vector<StringId> dependencies;
            if (auto imports{fields.optional(P::imports)}) {
                dependencies = names(*imports, "module imports");
            }
            if (auto registry{fields.optional(P::types)}) {
                registry_name = parser_.identifier(*registry, "type registry module");
                dependencies.push_back(registry_name);
            }
            if (auto output{fields.optional(P::output_root)}) {
                destination = output_path(*output, "output root");
            }
            auto const target{project.append(
                module_name, std::move(source), registry_name, destination, dependencies)};
            if (auto const artifact{fields.optional(P::artifact)}) {

                if (!syntax_.is_list(*artifact) || syntax_.children(*artifact).size() != 2) {
                    parser_.fail(*artifact,
                                 "Expected a documentation path and a list of root record tags");
                }
                auto const parts{syntax_.children(*artifact)};
                auto roots{names(parts[1], "root record tags")};
                sexpr::HandleRange range{
                    static_cast<std::uint32_t>(project.documentation_roots.size()),
                    static_cast<std::uint32_t>(roots.size())};
                project.documentation.add(
                    target, parser_.text_id(parts[0], "documentation path"), range);
                project.documentation_roots.append_range(roots);
            }
            if (auto outputs{fields.optional(P::material_artifacts)}) {
                if (!syntax_.is_list(*outputs)) {
                    parser_.fail(*outputs, "expected a list of material outputs");
                }
                std::set<StringId> names;
                for (auto entry : syntax_.children(*outputs)) {
                    if (syntax_.children(entry).size() != 2) {
                        parser_.fail(entry, "expected (material-name artifact-path)");
                    }
                    auto const name{parser_.identifier(syntax_.child(entry, 0), "material name")};
                    if (!names.insert(name).second) {
                        parser_.fail(entry, "duplicate material output setting");
                    }
                    project.material_outputs.add(
                        target, name, parser_.text_id(syntax_.child(entry, 1), "artifact path"));
                }
            }
        } catch (std::invalid_argument const& error) {
            parser_.fail(declaration, error.what());
        } catch (sexpr::SourceError const& error) {
            if (!first_error) {
                first_error = error.diagnostic();
            }
        }
    }
    if (first_error) {
        throw sexpr::SourceError{syntax_.sources().diagnostics(), syntax_.sources(), *first_error};
    }

    try {
        project.resolve();
    } catch (std::invalid_argument const& error) {
        parser_.fail(syntax_.forms(forms).front(), error.what());
    }
    return project;
}

}
