#pragma once

#include <lispb/indices.h>
#include <lispb/schema_initializer.h>

#include <cstdint>
#include <string>

namespace lispb {

struct Records;
struct S7Projection;
class SemanticModel;
class TypeGraph;

auto scheme_field_name(Strings const& strings, StringId name) -> std::string;
auto scheme_default(TypeGraph const& graph, std::uint32_t field) -> SchemaInitializer;
auto allows_none(Strings const& strings, SemanticModel const& semantic, SchemaInitializer value)
    -> bool;
auto required_field(S7Projection const& projection, StringId name, SchemaInitializer value) -> bool;
auto needs_construction(Records const& records, std::uint32_t member) -> bool;

}
