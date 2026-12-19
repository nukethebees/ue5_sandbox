#pragma once

#include <lispb/s7_projection.h>
#include <lispb/type_expressions.h>

#include <optional>
#include <vector>

namespace lispb {

struct EnumArrays {
    std::vector<std::optional<S7Projection>> s7_projection;
    TypeExpressions index_type;
    TypeExpressions value_type;
};

}
