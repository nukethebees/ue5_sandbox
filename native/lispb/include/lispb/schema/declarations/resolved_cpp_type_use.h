#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/schema/declarations/physical_type_use.h>

namespace lispb {

struct ResolvedCppTypeUse {
    cpp::CppTypeId cpp_type;
    PhysicalTypeUse physical;
};

} // namespace lispb
