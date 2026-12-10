#pragma once

#include <lispb/schema/declarations/declaration_handle.h>

#include <string>
#include <string_view>

namespace lispb::codegen::detail {
struct DeclarationEmission;
struct LoweringContext;

auto record_codec_header_path(std::string_view header, std::string_view codec) -> std::string;
void lower_record_codecs(LoweringContext& ctx,
                         DeclarationHandle record,
                         DeclarationEmission& emission);
}
