#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/resolved_cpp_type_use.h>

#include <string>

namespace lispb {

struct TypeRegistry;

auto resolve_type(TypeRefId reference, TypeRegistry const& types) -> cpp::CppTypeId;
auto resolve_type_use(TypeRefId reference, TypeRegistry const& types) -> ResolvedCppTypeUse;
auto native_spelling(std::string const& spelling) -> std::string;

} // namespace lispb
