#pragma once

#include <lispb/indices.h>

#include <string>

namespace lispb {

auto scheme_field_name(Strings const& strings, StringId name) -> std::string;

}
