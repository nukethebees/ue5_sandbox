#pragma once

#include <lispb/syntax/indices.h>
#include <material_gen/Diagnostic.h>
#include <material_gen/MaterialIR.h>

#include <expected>

namespace lispb {
class Syntax;
}

namespace material_synth {
struct TextureResolver;
auto analyze_declaration(lispb::Syntax& syntax,
                         lispb::SourceFileId source,
                         lispb::FormId declaration,
                         TextureResolver resolver) -> std::expected<ValidatedMaterial, Diagnostic>;

}
