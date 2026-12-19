#pragma once

#include "ioj/s7/field_constraints.h"
#include "ioj/s7/record_reader.h"
#include "ioj/settings/spark_range_reader.h"
#include "ioj/settings/spark_settings.h"

#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<presentation::SparkRendererSettings>
    : RecordReader<presentation::SparkRendererSettings> {
    template <std::size_t I>
    static void checks(auto&& check) {
        if constexpr (I == 0U) {
            check(ioj::s7::constraints::positive);
        }
        if constexpr (I == 1U) {
            check(ioj::s7::constraints::nonnegative, ioj::s7::constraints::finite);
        }
        if constexpr (I == 2U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 3U) {
            check(ioj::s7::constraints::nonnegative, ioj::s7::constraints::finite);
        }
        if constexpr (I == 4U) {
            check(ioj::s7::constraints::nonnegative, ioj::s7::constraints::finite);
        }
        if constexpr (I == 5U) {
            check(ioj::s7::constraints::nonnegative, ioj::s7::constraints::finite);
        }
    }
};
template <>
struct TypeReader<presentation::SparkBurstStyle> : RecordReader<presentation::SparkBurstStyle> {
    template <std::size_t I>
    static void checks(auto&& check) {
        if constexpr (I == 0U) {
            check(ioj::s7::constraints::nonnegative);
        }
        if constexpr (I == 4U) {
            check(ioj::s7::constraints::nonnegative, ioj::s7::constraints::finite);
        }
        if constexpr (I == 5U) {
            check(ioj::s7::constraints::finite,
                  ioj::s7::constraints::minimum(0),
                  ioj::s7::constraints::maximum(180));
        }
        if constexpr (I == 6U) {
            check(ioj::s7::constraints::nonnegative, ioj::s7::constraints::finite);
        }
    }
};
} // namespace ioj::s7
