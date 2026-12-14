#pragma once

#include <lispb/syntax/indices.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace material_synth {
class ValidatedMaterial;
}

namespace lispb {
struct Compilation;
class Strings;
class Syntax;

enum class MaterialHashSource : std::uint8_t { source_text, imported_graph };

auto analyze_material_declaration(lispb::Syntax& syntax,
                                  lispb::SourceFileId source,
                                  lispb::FormId declaration,
                                  Compilation& result,
                                  std::filesystem::path const& input,
                                  std::filesystem::path const& project_root)
    -> material_synth::ValidatedMaterial;
void generate_material(material_synth::ValidatedMaterial const& material,
                       Strings const& strings,
                       Compilation& result,
                       std::string_view source_text,
                       std::string const& source_path,
                       std::filesystem::path output,
                       MaterialHashSource hash_source);
auto dump_material_ir(material_synth::ValidatedMaterial const& material, Strings const& strings)
    -> std::string;

} // namespace lispb
