#pragma once

#include <lispb/syntax/indices.h>

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace material_synth {
struct MaterialIR;
}

namespace lispb {
struct Compilation;
class Syntax;

enum class MaterialHashSource : std::uint8_t { source_text, imported_graph };

void analyze_material_declaration(lispb::Syntax& syntax,
                                  lispb::SourceFileId source,
                                  lispb::FormId declaration,
                                  material_synth::MaterialIR& material,
                                  Compilation& result,
                                  std::filesystem::path const& input,
                                  std::filesystem::path const& project_root);
void generate_material(material_synth::MaterialIR const& material,
                       Compilation& result,
                       std::string_view source_text,
                       std::string const& source_path,
                       std::filesystem::path output,
                       MaterialHashSource hash_source);
auto dump_material_ir(material_synth::MaterialIR const& material) -> std::string;

} // namespace lispb
