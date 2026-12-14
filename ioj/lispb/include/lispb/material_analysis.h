#pragma once

#include <lispb/syntax/indices.h>
#include <material_gen/Diagnostic.h>

#include <expected>

namespace lispb {
class Syntax;
}

namespace material_synth {
struct MaterialIR;
struct TextureResolver;
auto analyze_declaration(lispb::Syntax& syntax,
                         lispb::SourceFileId source,
                         lispb::FormId declaration,
                         TextureResolver resolver,
                         MaterialIR& material) -> std::expected<void, Diagnostic>;

}
