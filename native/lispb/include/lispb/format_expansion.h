#pragma once

#include <lispb/syntax/reader.h>
#include <lispb/syntax/syntax.h>

#include <string>

namespace lispb::codegen {

auto format_expansion(lispb::Syntax const& syntax, lispb::HandleRange forms) -> std::string;

}
