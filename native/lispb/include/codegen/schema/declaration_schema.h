#pragma once

#include <codegen/schema/declaration_handle.h>
#include <lispb/indices.h>

#include <string>
#include <string_view>
#include <vector>

namespace lispb::codegen {

class Declarations;

auto declaration_name(Declarations const& declarations, DeclarationHandle declaration) -> StringId;
auto generated_cpp_names(Declarations const& declarations, DeclarationHandle declaration)
    -> std::vector<StringId>;
auto soa_namespace_name(std::string_view name) -> std::string;

} // namespace lispb::codegen
