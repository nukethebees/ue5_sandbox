#pragma once
#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/generated_file.h>
#include <lispb/schema/declarations/module_handle.h>

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace lispb {
class Declarations;
struct Manifest;
namespace schema {
class TypeGraph;
}
}

namespace lispb::cpp {
class CppIR;

auto scheme_constructors(Diagnostics& diagnostics, schema::TypeGraph const& graph)
    -> ErrorOr<std::string>;

struct ModuleLowerer {
    Diagnostics& diagnostics;
    CppIR& ir;
    schema::TypeGraph const& graph;

    auto lower_modules(Manifest const& manifest) -> ErrorOr<std::vector<ModuleId>>;

  private:
    auto lower_output(Declarations& store, ModuleHandle module) -> ErrorOr<std::vector<ModuleId>>;
};

struct ModuleRenderer {
    Diagnostics& diagnostics;
    CppIR& ir;

    auto render_modules(std::span<ModuleId const> modules) -> ErrorOr<std::vector<GeneratedFile>>;

  private:
    auto schema_files(std::span<ModuleId const> modules) -> std::vector<CppFileId>;
    auto render_files(std::span<CppFileId const> files) -> ErrorOr<std::vector<GeneratedFile>>;
};

struct FileFormatter {
    Diagnostics& diagnostics;
    std::filesystem::path const& project_root;

    auto format_files(std::span<GeneratedFile> files) -> DiagnosticId;
};
}
