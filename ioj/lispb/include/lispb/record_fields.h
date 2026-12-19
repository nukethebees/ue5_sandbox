#pragma once

#include <lispb/indices.h>

#include <cstdint>
#include <string>

namespace lispb {

struct Records;
auto scheme_field_name(Strings const& strings, StringId name) -> std::string;
auto needs_construction(Records const& records, std::uint32_t member) -> bool;

}
