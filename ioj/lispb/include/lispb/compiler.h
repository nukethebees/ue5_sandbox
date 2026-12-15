#pragma once
#include <lispb/compiled_target.h>
#include <lispb/compiler_storage.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/type_graph.h>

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
    auto compile(Project const& project, ProjectModuleId target) -> CompiledTarget&;
    auto analyze(Project const& project, ProjectModuleId target) -> CompiledTarget&;
    void lower();
    auto generate() -> CompiledTarget&;
  private:
    // Retain loaded sources and overlays for the next compilation.
    void reset_compilation();

    enum class Stage : std::uint8_t { empty, analyzed, lowered };

    struct LoweredFile {
        std::size_t index;
        std::size_t declaration;
    };
    Stage stage_{Stage::empty};
    std::vector<std::string> module_owners_;
    std::vector<LoweredFile> lowered_;
    std::vector<lispb::cpp::CppFileId> files_;
    std::vector<schema::TypeId> documentation_records_;
    std::filesystem::path documentation_path_;

    CompilerStorage storage_;
    lispb::Manifest manifest_;
    schema::TypeGraph types_;
    lispb::cpp::CppIR cpp_;
    CompiledTarget output_;
};

} // namespace lispb
