#pragma once

#include <lispb/error_or.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/schema_initializer.h>

#include <cstdint>
#include <string>
#include <vector>

namespace lispb {
struct RecordGroup;
struct TypeRegistry;
}

namespace lispb::schema {

class TypeGraph;

struct RecordFieldPath {
    // Empty for a direct field. Otherwise the leaf is accessed through this packed member.
    lispb::ChildOccurrenceId storage;
    lispb::ChildOccurrenceId member;
    lispb::ModuleHandle module;
};

enum class ArgumentKind : std::uint8_t { excluded, required, optional };

struct RecordArgument : RecordFieldPath {
    SchemaInitializer default_value;
    ArgumentKind kind{};
};

auto scheme_field_name(TypeGraph const& graph, lispb::ChildOccurrenceId member) -> std::string;

auto resolve_record_arguments(Diagnostics& diagnostics,
                              TypeGraph const& graph,
                              TypeRegistry const& types,
                              ModuleHandle module,
                              DeclarationHandle record) -> ErrorOr<std::vector<RecordArgument>>;

auto record_fields(Diagnostics& diagnostics,
                   TypeGraph const& graph,
                   lispb::ModuleHandle module,
                   lispb::DeclarationHandle record) -> ErrorOr<std::vector<RecordFieldPath>>;
auto record_group_fields(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         lispb::ModuleHandle module,
                         lispb::DeclarationHandle record,
                         lispb::RecordGroup const& group) -> ErrorOr<std::vector<RecordFieldPath>>;

}
