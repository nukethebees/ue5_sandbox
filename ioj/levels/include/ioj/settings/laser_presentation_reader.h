#pragma once

#include "ioj/s7/field_constraints.h"
#include "ioj/s7/record_reader.h"
#include "ioj/settings/laser_presentation.h"
#include "ioj/settings/spark_settings_reader.h"

#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<settings::LaserPresentation> : RecordReader<settings::LaserPresentation> {
    template <std::size_t I>
    static void checks(auto&& check) {
        if constexpr (I == 1U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 2U) {
            check(ioj::s7::constraints::finite);
        }
    }
};
} // namespace ioj::s7
