#pragma once

#include <lispb/handle_range.h>
#include <lispb/syntax_indices.h>

#include <string>

namespace lispb {
class Strings;

auto format_expansion(Strings const& strings,
                      Tokens const& tokens,
                      Forms const& forms,
                      lispb::HandleRange roots) -> std::string;

}
