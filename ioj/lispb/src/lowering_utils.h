#include <lispb/cpp/indices.h>
#pragma once
#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/node_id.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/schema_initializer.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/syntax/indices.h>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp::detail {

auto enum_count_specialization(LoweringContext& ctx, CppTypeId enum_type, std::size_t count)
    -> NodeId;
auto enum_strings_specialization(LoweringContext& ctx,
                                 std::string_view qualified,
                                 std::string_view category,
                                 std::span<std::string const> names) -> ErrorOr<NodeId>;

auto lower_schema_function(LoweringContext& ctx,
                           TypeId owner,
                           FunctionSchemaId schema,
                           std::optional<Nodes> body = std::nullopt,
                           bool inline_header_definition = false) -> FunctionDefinition;
auto lower_initializer(LoweringContext& ctx, SchemaInitializer initializer, CppTypeId destination)
    -> Syntax;
auto lower_member_type(LoweringContext& ctx, ResolvedChildId member) -> CppTypeId;

auto join_lines(LoweringContext const& ctx, std::span<StringId const> values) -> std::string;
auto source_include(LoweringContext const& ctx, ModuleSettingsId settings) -> std::string;
auto schema_dependencies(LoweringContext const& ctx, std::span<TypeId const> names)
    -> std::vector<TypeDependencyId>;
}
