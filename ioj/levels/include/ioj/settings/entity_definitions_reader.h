#pragma once

#include "ioj/s7/field_constraints.h"
#include "ioj/s7/record_reader.h"
#include "ioj/settings/entity_definitions.h"

#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<settings::TurretDefinition> : RecordReader<settings::TurretDefinition> {
    template <std::size_t I>
    static void checks(auto&& check) {
        if constexpr (I == 0U) {
            check(ioj::s7::constraints::finite);
        }
    }
};
} // namespace ioj::s7
