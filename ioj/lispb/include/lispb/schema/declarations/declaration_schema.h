#pragma once

#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_handle.h>

#include <string>
#include <string_view>
#include <vector>

namespace lispb {

class Declarations;
class Strings;

auto declaration_name(Declarations const& declarations, DeclarationHandle declaration) -> StringId;
auto generated_cpp_names(Strings& strings,
                         Declarations const& declarations,
                         DeclarationHandle declaration) -> std::vector<StringId>;
auto soa_namespace_name(std::string_view name) -> std::string;
auto title_case_identifier(std::string_view identifier) -> std::string;
auto snake_case_type_name(std::string_view name, bool strip_unreal_prefix = true) -> std::string;

} // namespace lispb
