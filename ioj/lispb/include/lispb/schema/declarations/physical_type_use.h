#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/physical_type_form.h>
#include <lispb/schema/declarations/physical_type_use_flags.h>

#include <string>

namespace lispb {

namespace cpp {
class CppTypes;
}

struct PhysicalTypeUse {
    PhysicalTypeForm form{PhysicalTypeForm::unsupported};
    StringId object_spelling;
    PhysicalTypeUseFlags flags;

    auto contains_value() const -> bool {
        return form == PhysicalTypeForm::value && flags.names_semantic_type();
    }
};

auto classify_physical_type_use(cpp::CppTypes& types, cpp::CppTypeId type) -> PhysicalTypeUse;
auto physical_type_diagnostic(cpp::CppTypes const& types, cpp::CppTypeId type) -> std::string;

} // namespace lispb
