#pragma once

#include "ioj/s7/field_constraints.h"
#include "ioj/s7/record_reader.h"
#include "ioj/s7/srgb_colour_reader.h"
#include "ioj/settings/soft_target.h"

#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<settings::SoftTarget> : RecordReader<settings::SoftTarget> {
    template <std::size_t I>
    static void checks(auto&& check) {
        if constexpr (I == 2U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 3U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 4U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 5U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 6U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 7U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 8U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 9U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 10U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 11U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 12U) {
            check(ioj::s7::constraints::finite);
        }
    }
};
} // namespace ioj::s7
