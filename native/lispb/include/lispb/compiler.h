#pragma once
#include <codegen/ast/cpp_ir.h>
#include <codegen/schema/manifest.h>
#include <kernel_codegen/document.h>
#include <kernel_codegen/module_analysis.h>
#include <lispb/compiled_target.h>
#include <lispb/compiler_storage.h>
#include <lispb/language_keyword.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/type_graph.h>
#include <material_gen/MaterialIR.h>
#include <slate_codegen/document.h>

#include <filesystem>
#include <string>
#include <vector>

namespace lispb {
class Project;

class Compiler {
  public:
    Compiler();

    auto types() const -> schema::TypeGraph const& { return types_; }
    auto storage() -> CompilerStorage& { return storage_; }
    auto compile(Project const& project,
                 ProjectModuleId target,
                 std::filesystem::path const& build_root) -> CompiledTarget&;
    auto analyze(Project const& project,
                 ProjectModuleId target,
                 std::filesystem::path const& build_root) -> CompiledTarget&;
    void lower();
    auto generate(Project const& project) -> CompiledTarget&;
    auto expand(Project const& project, ProjectModuleId target) -> std::string;
    auto dump_material(Project const& project,
                       ProjectModuleId target,
                       std::filesystem::path const& build_root) -> std::string;
  private:
    // Retain loaded sources and overlays for the next compilation.
    void reset_compilation();

    struct DeclarationOutput {
        LanguageKeyword kind;
        std::size_t index;
        std::string owner;
    };
    struct MaterialSource {
        codegen::sexpr::SourceFileId file;
        ProjectModuleId module;
        std::filesystem::path destination;
    };
    std::vector<DeclarationOutput> declarations_;
    std::vector<DeclarationOutput> lowered_;
    std::vector<kernel_codegen::detail::ModuleAnalysis> kernel_analyses_;
    std::vector<std::string> slate_sources_;
    std::vector<MaterialSource> material_sources_;
    std::vector<codegen::CppFileId> files_;
    std::vector<schema::TypeId> documentation_records_;
    std::filesystem::path documentation_path_;

    CompilerStorage storage_;
    codegen::Manifest manifest_;
    schema::TypeGraph types_;
    codegen::CppIR cpp_;
    kernel_codegen::detail::Document kernel_;
    slate_codegen::detail::Document slate_;
    std::vector<material_synth::MaterialIR> materials_;
    CompiledTarget output_;
};

} // namespace lispb
