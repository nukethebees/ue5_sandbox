#pragma once

#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/type_definition_id.h>

#include <optional>
#include <string_view>

namespace lispb::schema {
class TypeGraph;
}

namespace lispb::codegen::detail {

auto packed_unsigned_width(std::string_view spelling) -> std::optional<int>;
auto packed_signed_width(std::string_view spelling) -> std::optional<int>;
auto find_integer_domain(TypeRefId reference, schema::TypeGraph const& graph, ModuleHandle module)
    -> std::optional<schema::TypeDefinitionId>;

} // namespace lispb::codegen::detail
