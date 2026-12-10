#pragma once

#include <codegen/sexpr/indices.h>

#include <filesystem>
#include <string>

namespace material_synth {
struct MaterialIR;
}

namespace lispb {
struct Compilation;
namespace codegen::sexpr {
class Syntax;
}

void compile_material(codegen::sexpr::Syntax& syntax,
                      codegen::sexpr::SourceFileId source,
                      codegen::sexpr::FormId declaration,
                      material_synth::MaterialIR& material,
                      Compilation& result,
                      std::filesystem::path const& input,
                      std::filesystem::path const& project_root,
                      std::filesystem::path output,
                      bool has_includes,
                      bool emit);
auto dump_material_ir(material_synth::MaterialIR const& material) -> std::string;

} // namespace lispb
