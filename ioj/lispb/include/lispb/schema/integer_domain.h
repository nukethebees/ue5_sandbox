#pragma once

#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/indices.h>

#include <optional>

namespace lispb {
class Declarations;

auto integer_domain(Declarations const& declarations, TypeId type)
    -> std::optional<IntegerDomainId>;
}
