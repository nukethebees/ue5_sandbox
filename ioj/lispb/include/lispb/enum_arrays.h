#pragma once

#include <lispb/type_id.h>

#include <vector>

namespace lispb {

struct EnumArrays {
    std::vector<TypeId> index_type;
    std::vector<TypeId> value_type;
};

}
