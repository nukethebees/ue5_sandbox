#pragma once

#include <ioj/virtual_array.h>

#include <bee/type_id.h>

namespace bee {

struct EnumArrays {
    ioj::VirtualArray<TypeId> index_type;
    ioj::VirtualArray<TypeId> value_type;
};

}
