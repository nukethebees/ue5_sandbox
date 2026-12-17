#pragma once

#include <lispb/schema/indices.h>

namespace lispb::detail {

struct TypeDependencyEdge {
    TypeId owner;
    TypeId target;
};

}
