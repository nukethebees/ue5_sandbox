#pragma once

#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>

#include <vector>

namespace lispb::codegen {
struct RecordGroup;
}

namespace lispb::schema {

class TypeGraph;

struct RecordFieldPath {
    // Empty for a direct field. Otherwise the leaf is accessed through this packed member.
    codegen::ChildOccurrenceId storage;
    codegen::ChildOccurrenceId member;
    codegen::ModuleHandle module;
};

auto record_fields(TypeGraph const& graph,
                   codegen::ModuleHandle module,
                   codegen::DeclarationHandle record) -> std::vector<RecordFieldPath>;
auto record_group_fields(TypeGraph const& graph,
                         codegen::ModuleHandle module,
                         codegen::DeclarationHandle record,
                         codegen::RecordGroup const& group) -> std::vector<RecordFieldPath>;

}
