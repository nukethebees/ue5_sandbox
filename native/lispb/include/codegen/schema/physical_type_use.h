#pragma once

#include <codegen/ast/indices.h>
#include <codegen/schema/physical_type_form.h>
#include <codegen/schema/physical_type_use_flags.h>
#include <lispb/indices.h>

#include <string>

namespace lispb::codegen {

class CppTypes;

struct PhysicalTypeUse {
    PhysicalTypeForm form{PhysicalTypeForm::unsupported};
    StringId object_spelling;
    PhysicalTypeUseFlags flags;

    auto contains_value() const -> bool {
        return form == PhysicalTypeForm::value && flags.names_semantic_type();
    }
};

auto classify_physical_type_use(CppTypes& types, CppTypeId type) -> PhysicalTypeUse;
auto physical_type_diagnostic(CppTypes const& types, CppTypeId type) -> std::string;

} // namespace lispb::codegen
