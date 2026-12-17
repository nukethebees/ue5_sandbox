#pragma once
#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/generated_file.h>

#include <filesystem>
#include <span>
#include <string>
#include <vector>
namespace lispb {
struct Manifest;
namespace schema {
class TypeGraph;
}
}
namespace lispb::cpp {
class CppIR;
auto scheme_constructors(Diagnostics& diagnostics, schema::TypeGraph const& graph)
    -> ErrorOr<std::string>;
auto lower_modules(Diagnostics& diagnostics,
                   CppIR& ir,
                   Manifest const& manifest,
                   schema::TypeGraph const& graph) -> ErrorOr<std::vector<ModuleId>>;
auto format_files(Diagnostics& diagnostics,
                  std::span<GeneratedFile> files,
                  std::filesystem::path const& project_root) -> DiagnosticId;
auto render_modules(Diagnostics& diagnostics, CppIR& ir, std::span<ModuleId const> modules)
    -> ErrorOr<std::vector<GeneratedFile>>;
}
