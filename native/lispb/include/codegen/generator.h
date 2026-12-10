#pragma once
#include <codegen/ast/indices.h>
#include <codegen/generated_file.h>
#include <codegen/schema/module_handle.h>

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
auto render_modules(CppIR& ir, std::span<ModuleId const> modules) -> std::vector<GeneratedFile>;
void compile_schema(CompilerStorage& storage,
                    CppIR& ir,
                    Manifest& manifest,
                    schema::TypeGraph& graph,
                    Compilation& output,
                    std::filesystem::path const& types,
                    std::span<std::filesystem::path const> modules,
                    bool emit);
}
