#pragma once

#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/syntax.h>

#include <string>

namespace lispb::codegen {

auto format_expansion(lispb::codegen::sexpr::Syntax const& syntax,
                      lispb::codegen::sexpr::HandleRange forms) -> std::string;

}
