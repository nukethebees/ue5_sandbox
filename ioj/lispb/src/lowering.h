#pragma once

#include "cpp_requests.h"
#include "declaration_emission.h"
#include "lowering_context.h"

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/error_or.h>
#include <lispb/type_id.h>

#include <span>
#include <vector>

namespace lispb {
class Constants;
struct S7Exports;
}

namespace lispb::cpp::detail {

auto assemble_module(LoweringContext& ctx,
                     FileOptions const& settings,
                     std::span<DeclarationEmission> emissions,
                     S7Exports const& exports) -> std::vector<CppFileDefinition>;
auto lower_record(LoweringContext& ctx, Constants const& constants, TypeId schema)
    -> DeclarationEmission;
auto lower_packed_value(LoweringContext& ctx, TypeId semantic_type) -> ErrorOr<DeclarationEmission>;
auto lower_enum(LoweringContext& ctx, TypeId schema) -> ErrorOr<DeclarationEmission>;
auto lower_soa_declaration(LoweringContext& ctx, TypeId schema) -> ErrorOr<DeclarationEmission>;

} // namespace lispb::cpp::detail
