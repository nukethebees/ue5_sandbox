#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#pragma once
#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/node_id.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/schema_initializer.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/type_registry.h>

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
                           FunctionSchemaId schema,
                           std::optional<Nodes> body = std::nullopt,
                           bool inline_header_definition = false) -> ErrorOr<FunctionDefinition>;
auto lower_initializer(LoweringContext& ctx, SchemaInitializer initializer, CppTypeId destination)
    -> ErrorOr<Syntax>;
auto lower_member_type(LoweringContext& ctx, ChildOccurrenceId member) -> CppTypeId;

auto join_lines(LoweringContext const& ctx, SchemaRange<StringId> values) -> std::string;
auto source_include(LoweringContext const& ctx, ModuleSettingsId settings) -> std::string;
void append_type_dependencies(std::vector<TypeDependencyId>& result,
                              std::string const& key,
                              TypeRegistry const& types);

} // namespace lispb::cpp::detail
