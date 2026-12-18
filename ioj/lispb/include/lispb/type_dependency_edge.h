#pragma once

#include <lispb/schema_indices.h>

#include <cstdint>

namespace lispb::detail {

struct TypeDependencyEdge {
    std::uint32_t owner;
    TypeId target;
};

}
