#pragma once

#include <lispb/syntax/reader.h>
#include <lispb/syntax/syntax.h>

#include <string>

namespace lispb {

auto format_expansion(lispb::Syntax const& syntax, lispb::HandleRange forms) -> std::string;

}
