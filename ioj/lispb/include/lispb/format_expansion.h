#pragma once

#include <ioj/index_span.h>

#include <lispb/syntax_indices.h>

#include <string>

namespace lispb {
class Strings;

auto format_expansion(Strings const& strings,
                      Tokens const& tokens,
                      Forms const& forms,
                      ioj::IndexSpan roots) -> std::string;

}
