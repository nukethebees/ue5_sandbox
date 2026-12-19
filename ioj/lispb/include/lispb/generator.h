#pragma once
#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/error_or.h>
#include <lispb/text_artifact.h>

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace lispb {
class SemanticModel;
class TypeGraph;
}

namespace lispb::cpp {
class CppIR;
struct CppExport;

auto scheme_constructors(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         SemanticModel const& semantic) -> ErrorOr<std::string>;

struct ModuleLowerer {
    Diagnostics& diagnostics;
    CppIR& ir;
    TypeGraph const& graph;
    SemanticModel const& semantic;

    auto lower_modules(CppExport output) -> ErrorOr<std::vector<CppFileDefinition>>;
};

struct ModuleRenderer {
    Diagnostics& diagnostics;
    CppIR const& ir;

    auto render_files(std::span<CppFileDefinition const> files)
        -> ErrorOr<std::vector<TextArtifact>>;
};

struct FileFormatter {
    Diagnostics& diagnostics;
    std::filesystem::path const& project_root;

    auto format_files(std::span<TextArtifact> files) -> DiagnosticId;
};
}
