#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>

#include <optional>
#include <string>
#include <string_view>

namespace lispb::schema {
class TypeGraph;
}

namespace lispb::cpp {
class CppIR;
}
namespace lispb {
class Declarations;
struct TypeRegistry;
}

namespace lispb::cpp::detail {

struct LoweringContext {
    CppIR& ir;
    Diagnostics& diagnostics;
    Declarations& declarations;
    TypeRegistry const& types;
    schema::TypeGraph const& semantic;
    ModuleHandle module;

    auto resolve(TypeRefId reference) const -> CppTypeId;
    auto for_declaration(DeclarationHandle declaration) const -> LoweringContext;
    auto nested_declaration(SoaMemberId member) const -> DeclarationHandle;
    auto text(StringId value) const -> std::string;

    auto optional_text(std::optional<StringId> value) const -> std::optional<std::string>;
};

} // namespace lispb::cpp::detail
