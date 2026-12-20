#pragma once

#include <lispb/syntax_indices.h>

#include <string>

namespace lispb {
class Strings;

auto format_expansion(Strings const& strings,
                      Tokens const& tokens,
                      Forms const& forms,
                      FormSpan root_form_span) -> std::string;

}
