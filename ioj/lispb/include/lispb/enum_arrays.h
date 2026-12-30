#pragma once

#include <ioj/virtual_array.h>

#include <lispb/type_id.h>

namespace lispb {

struct EnumArrays {
    ioj::VirtualArray<TypeId> index_type;
    ioj::VirtualArray<TypeId> value_type;
};

}
