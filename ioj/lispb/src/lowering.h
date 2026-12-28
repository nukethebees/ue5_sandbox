#pragma once

#include "cpp_export.h"
#include "declaration_emission.h"
#include "lowering_context.h"
#include "type_layouts.h"

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/type_id.h>

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace lispb {
class Constants;
struct S7Exports;
}

namespace lispb::cpp::detail {

struct PhysicalColumn {
    std::string field;
    CppTypeId type;
    TypeId logical;
    TypeLayout layout;
    std::size_t region_offset;
    std::size_t padding;
};

auto assemble_module(LoweringContext& ctx,
                     FileOptions const& settings,
                     std::span<DeclarationEmission> emissions,
                     S7Exports const& exports) -> std::vector<CppFileDefinition>;
auto lower_record(LoweringContext& ctx, Constants const& constants, TypeId schema)
    -> DeclarationEmission;
auto lower_packed_value(LoweringContext& ctx, TypeId semantic_type) -> ErrorOr<DeclarationEmission>;
auto lower_enum(LoweringContext& ctx, TypeId schema) -> ErrorOr<DeclarationEmission>;
auto resolve_soa_columns(LoweringContext& ctx, TypeId schema)
    -> ErrorOr<std::vector<PhysicalColumn>>;
auto lower_soa_declaration(LoweringContext& ctx, TypeId schema, std::span<PhysicalColumn> columns)
    -> ErrorOr<DeclarationEmission>;

} // namespace lispb::cpp::detail
