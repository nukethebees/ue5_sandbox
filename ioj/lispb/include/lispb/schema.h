#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/resolved_cpp_type_use.h>

#include <optional>
#include <string>

namespace lispb {

class Declarations;

auto resolve_type_use(Diagnostics& diagnostics,
                      TypeRefId reference,
                      Declarations& declarations,
                      std::optional<StringId> declared = {}) -> ErrorOr<ResolvedCppTypeUse>;
auto native_spelling(std::string const& spelling) -> std::string;

} // namespace lispb
