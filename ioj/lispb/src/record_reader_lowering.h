#pragma once

#include <lispb/schema/declarations/declaration_handle.h>

#include <string>
#include <string_view>

namespace lispb::cpp::detail {
struct DeclarationEmission;
struct LoweringContext;

auto record_reader_header_path(std::string_view header) -> std::string;
void lower_record_reader(LoweringContext& ctx,
                         DeclarationHandle record,
                         DeclarationEmission& emission);
}
