#pragma once

#include <lispb/generated_file.h>
#include <lispb/indices.h>
#include <lispb/project_module_id.h>
#include <lispb/publication_options.h>

#include <span>

namespace lispb {
struct Compilation;
class SemanticModel;
class TypeGraph;

auto publication_options(Project const& project, ProjectModuleId target) -> PublicationOptions;

void collect_cpp_artifacts(Compilation& compilation, std::span<cpp::GeneratedFile> rendered);

auto generate_constructors(Diagnostics& diagnostics,
                           Compilation& compilation,
                           Project const& project,
                           TypeGraph const& graph,
                           SemanticModel const& semantic,
                           StringId path) -> DiagnosticId;

auto generate_documentation(Diagnostics& diagnostics,
                            Compilation& compilation,
                            Project const& project,
                            ProjectModuleId target,
                            TypeGraph const& graph,
                            SemanticModel const& semantic) -> DiagnosticId;
}
