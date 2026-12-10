#pragma once

#include <lispb/schema/indices.h>

namespace lispb::detail {

struct TypeDependencyEdge {
    schema::TypeId owner;
    schema::TypeId target;
};

}
