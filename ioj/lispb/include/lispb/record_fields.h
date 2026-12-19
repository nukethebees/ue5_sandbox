#pragma once

#include <lispb/indices.h>
#include <lispb/schema_indices.h>

#include <string>

namespace lispb {

struct Records;

auto scheme_field_name(Strings const& strings, StringId name) -> std::string;
auto reader_needs_construction(Records const& records, TypeId record) -> bool;

}
