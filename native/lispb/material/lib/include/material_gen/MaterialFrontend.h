#pragma once

#include <lispb/syntax/indices.h>

#include <vector>

namespace lispb {
class Syntax;
}

namespace material_synth {
struct Diagnostic;
struct MaterialIR;
struct TextureResolver;
auto analyze(lispb::Syntax& syntax,
             lispb::SourceFileId source,
             TextureResolver texture_resolver,
             MaterialIR& material) -> std::vector<Diagnostic>;

auto analyze_declaration(lispb::Syntax& syntax,
                         lispb::SourceFileId source,
                         lispb::FormId declaration,
                         TextureResolver resolver,
                         MaterialIR& material) -> std::vector<Diagnostic>;

}
