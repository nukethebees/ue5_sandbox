#pragma once

#include <lispb/generated_file.h>
#include <lispb/indices.h>

#include <filesystem>
#include <span>
#include <string_view>

namespace lispb {
struct Compilation;
class SemanticModel;
class TypeGraph;

void collect_cpp_artifacts(Compilation& compilation, std::span<cpp::GeneratedFile> rendered);

auto generate_constructors(Diagnostics& diagnostics,
                           Compilation& compilation,
                           TypeGraph const& graph,
                           SemanticModel const& semantic,
                           StringId path) -> DiagnosticId;

auto generate_documentation(Diagnostics& diagnostics,
                            Compilation& compilation,
                            TypeGraph const& graph,
                            SemanticModel const& semantic,
                            std::filesystem::path const& path,
                            std::span<std::string_view const> roots) -> DiagnosticId;
}
