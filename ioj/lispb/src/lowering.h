#pragma once

#include "declaration_emission.h"
#include "lowering_context.h"

#include <lispb/cpp/indices.h>
#include <lispb/declaration_indices.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/facades.h>
#include <lispb/indices.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/soas.h>

#include <map>
#include <optional>
#include <span>
#include <vector>

namespace lispb::cpp::detail {

auto assemble_module(LoweringContext& ctx,
                     FileOptions const& settings,
                     std::span<DeclarationEmission> emissions) -> std::vector<ModuleId>;
auto lower_record(LoweringContext& ctx, TypeId schema) -> DeclarationEmission;
auto lower_packed_value(LoweringContext& ctx, TypeId semantic_type) -> DeclarationEmission;
auto lower_enum(LoweringContext& ctx, TypeId schema) -> ErrorOr<DeclarationEmission>;
auto lower_soa_declaration(LoweringContext& ctx, TypeId schema) -> DeclarationEmission;
auto lower_facade(LoweringContext& ctx, TypeId facade) -> DeclarationEmission;
auto lower_settings_module(LoweringContext& ctx, SettingsRequest const& module)
    -> ErrorOr<std::vector<ModuleId>>;

} // namespace lispb::cpp::detail
