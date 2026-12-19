#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/indices.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>

#include <cstdint>
#include <string>

namespace lispb {

struct RecordFieldPath {
    // Empty for a direct field. Otherwise the leaf is accessed through this packed member.
    RecordMemberId storage;
    RecordMemberId member;
};

enum class ArgumentKind : std::uint8_t { excluded, required, optional };

struct RecordArgument : RecordFieldPath {
    SchemaInitializer default_value;
    ArgumentKind kind{};
    std::uint8_t allows_none{};
};

auto scheme_field_name(Strings const& strings, StringId name) -> std::string;

class SemanticModel;
class TypeGraph;
auto scheme_default(TypeGraph const& graph, RecordMemberId field) -> SchemaInitializer;
auto allows_none(Strings const& strings, SemanticModel const& semantic, SchemaInitializer value)
    -> bool;

struct Records;
auto needs_construction(Records const& records, RecordArgument const& argument) -> bool;
auto needs_reader(Records const& records, TypeId record) -> bool;

}
