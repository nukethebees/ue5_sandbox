#pragma once
#include <lispb/artifact_kind.h>
#include <lispb/compiled_target.h>
#include <lispb/compiler_storage.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/kernel/document.h>
#include <lispb/kernel/module_analysis.h>
#include <lispb/language_keyword.h>
#include <lispb/material_compiler.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/type_graph.h>
#include <lispb/slate/document.h>
#include <material_gen/MaterialIR.h>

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
    auto generate() -> CompiledTarget&;
    auto expand(Project const& project, ProjectModuleId target) -> std::string;
    auto dump_material(Project const& project,
                       ProjectModuleId target,
                       std::filesystem::path const& build_root) -> std::string;
  private:
    // Retain loaded sources and overlays for the next compilation.
    void reset_compilation();

    enum class Stage : std::uint8_t { empty, analyzed, lowered };

    struct DeclarationOutput {
        LanguageKeyword kind;
        std::size_t index;
        std::string owner;
    };
    struct LoweredFile {
        ArtifactKind kind;
        std::size_t index;
        std::size_t declaration;
    };
    struct MaterialSource {
        lispb::SourceFileId file;
        std::string path;
        MaterialHashSource hash_source;
        std::filesystem::path destination;
    };
    Stage stage_{Stage::empty};
    std::vector<DeclarationOutput> declarations_;
    std::vector<LoweredFile> lowered_;
    std::vector<lispb::kernel::ModuleAnalysis> kernel_analyses_;
    std::vector<std::string> slate_sources_;
    std::vector<MaterialSource> material_sources_;
    std::vector<lispb::cpp::CppFileId> files_;
    std::vector<schema::TypeId> documentation_records_;
    std::filesystem::path documentation_path_;

    CompilerStorage storage_;
    lispb::Manifest manifest_;
    schema::TypeGraph types_;
    lispb::cpp::CppIR cpp_;
    lispb::kernel::Document kernel_;
    lispb::slate::Document slate_;
    std::vector<material_synth::ValidatedMaterial> materials_;
    CompiledTarget output_;
};

} // namespace lispb
