#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/indices.h>
#include <lispb/schema_initializer.h>

#include <string>

namespace lispb {

struct Records;
struct S7Projection;
class SemanticModel;
class TypeGraph;

auto scheme_field_name(Strings const& strings, StringId name) -> std::string;
auto scheme_default(TypeGraph const& graph, RecordMemberId field) -> SchemaInitializer;
auto allows_none(Strings const& strings, SemanticModel const& semantic, SchemaInitializer value)
    -> bool;
auto required_field(S7Projection const& projection, StringId name, SchemaInitializer value) -> bool;
auto needs_construction(Records const& records, RecordMemberId member) -> bool;

}
