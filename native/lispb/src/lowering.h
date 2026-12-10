#pragma once

#include "declaration_emission.h"
#include "lowering_context.h"

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/normal_module_schemas.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/settings_module_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/declarations/union_schemas.h>
#include <lispb/schema/indices.h>

#include <map>
#include <optional>
#include <span>
#include <vector>

namespace lispb::codegen::detail {

auto assemble_module(LoweringContext& ctx,
                     ModuleSettingsId settings,
                     std::span<DeclarationEmission> emissions) -> std::vector<ModuleId>;
auto lower_record(LoweringContext& ctx, DeclarationHandle schema) -> DeclarationEmission;
auto lower_union(LoweringContext& ctx, DeclarationHandle schema) -> DeclarationEmission;
auto lower_packed_value(LoweringContext& ctx,
                        DeclarationHandle schema,
                        schema::TypeId semantic_type) -> DeclarationEmission;
auto lower_enum(LoweringContext& ctx, DeclarationHandle schema, ModuleSettingsId settings)
    -> DeclarationEmission;
auto lower_soa_declaration(LoweringContext& ctx, DeclarationHandle schema) -> DeclarationEmission;
auto lower_facade(LoweringContext& ctx, DeclarationHandle facade) -> DeclarationEmission;
auto lower_settings_module(LoweringContext& ctx, ModuleHandle module) -> std::vector<ModuleId>;

} // namespace lispb::codegen::detail
