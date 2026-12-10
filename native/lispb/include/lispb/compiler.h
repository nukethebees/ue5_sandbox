#pragma once
#include <codegen/ast/cpp_ir.h>
#include <codegen/schema/manifest.h>
#include <kernel_codegen/document.h>
#include <lispb/compile_mode.h>
#include <lispb/compiled_target.h>
#include <lispb/compiler_storage.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/type_graph.h>
#include <material_gen/MaterialIR.h>
#include <slate_codegen/document.h>

#include <cstddef>
#include <filesystem>
#include <string>

namespace lispb {
class Project;

class Compiler {
  public:
    Compiler();

    auto types() const -> schema::TypeGraph const& { return types_; }
    auto storage() -> CompilerStorage& { return storage_; }
    auto compile(Project const& project,
                 ProjectModuleId target,
                 std::filesystem::path const& build_root,
                 CompileMode mode = CompileMode::generate) -> CompiledTarget&;
    auto expand(Project const& project, ProjectModuleId target) -> std::string;
    auto dump_material(Project const& project,
                       ProjectModuleId target,
                       std::filesystem::path const& build_root) -> std::string;
  private:
    // Retain loaded sources and overlays for the next compilation.
    void reset_compilation();

    CompilerStorage storage_;
    codegen::Manifest manifest_;
    schema::TypeGraph types_;
    codegen::CppIR cpp_;
    kernel_codegen::detail::Document kernel_;
    slate_codegen::detail::Document slate_;
    material_synth::MaterialIR material_;
    CompiledTarget output_;
    std::size_t material_count_{};
};

} // namespace lispb
