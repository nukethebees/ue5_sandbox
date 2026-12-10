#pragma once

#include <codegen/sexpr/indices.h>
#include <lispb/project_module_id.h>

#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace material_synth {
struct MaterialIR;
}

namespace lispb {
struct Compilation;
namespace codegen::sexpr {
class Syntax;
}

void analyze_material_declaration(codegen::sexpr::Syntax& syntax,
                                  codegen::sexpr::SourceFileId source,
                                  codegen::sexpr::FormId declaration,
                                  material_synth::MaterialIR& material,
                                  Compilation& result,
                                  std::filesystem::path const& input,
                                  std::filesystem::path const& project_root);
void generate_material(material_synth::MaterialIR const& material,
                       Compilation& result,
                       std::string_view source_text,
                       std::string const& source_path,
                       std::filesystem::path output,
                       std::span<ProjectModuleId const> imports);
auto dump_material_ir(material_synth::MaterialIR const& material) -> std::string;

} // namespace lispb
