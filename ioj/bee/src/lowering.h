#pragma once

#include "cpp_requests.h"
#include "declaration_emission.h"
#include "lowering_context.h"

#include <bee/cpp/cpp_file_definition.h>
#include <bee/error_or.h>
#include <bee/type_id.h>

#include <span>
#include <vector>

namespace bee {
class Constants;
struct S7Exports;
}

namespace bee::cpp::detail {

auto assemble_module(LoweringContext& ctx,
                     FileOptions const& settings,
                     std::span<DeclarationEmission> emissions,
                     S7Exports const& exports) -> std::vector<CppFileDefinition>;
auto lower_record(LoweringContext& ctx, Constants const& constants, TypeId schema)
    -> DeclarationEmission;
auto lower_packed_value(LoweringContext& ctx, TypeId semantic_type) -> ErrorOr<DeclarationEmission>;
auto lower_enum(LoweringContext& ctx, TypeId schema) -> ErrorOr<DeclarationEmission>;
auto lower_soa_declaration(LoweringContext& ctx, TypeId schema) -> ErrorOr<DeclarationEmission>;

} // namespace bee::cpp::detail
