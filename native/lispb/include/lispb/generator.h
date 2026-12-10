#pragma once
#include <lispb/cpp/indices.h>
#include <lispb/generated_file.h>
#include <lispb/schema/declarations/module_handle.h>

#include <filesystem>
#include <span>
#include <vector>
namespace lispb {
struct CompilerStorage;
struct Compilation;
namespace schema {
class TypeGraph;
}
}
namespace lispb::codegen {
class CppIR;
struct Manifest;
auto lower_schema_module(CppIR& ir,
                         Manifest& manifest,
                         schema::TypeGraph const& graph,
                         ModuleHandle module) -> std::vector<ModuleId>;
auto lower_modules(CppIR& ir, Manifest& manifest, schema::TypeGraph const& graph)
    -> std::vector<ModuleId>;
auto schema_files(CppIR& ir, std::span<ModuleId const> modules) -> std::vector<CppFileId>;
auto render_files(CppIR& ir, std::span<CppFileId const> files) -> std::vector<GeneratedFile>;
void format_files(std::span<GeneratedFile> files, std::filesystem::path const& project_root);
auto render_modules(CppIR& ir, std::span<ModuleId const> modules) -> std::vector<GeneratedFile>;
}
