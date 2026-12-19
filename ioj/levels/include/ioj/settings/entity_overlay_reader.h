#pragma once

#include "ioj/s7/field_constraints.h"
#include "ioj/s7/record_reader.h"
#include "ioj/s7/srgb_colour_reader.h"
#include "ioj/settings/entity_overlay.h"
#include "ioj/settings/soft_target_reader.h"

#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<settings::EntityOverlay> : RecordReader<settings::EntityOverlay> {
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
    }
};
} // namespace ioj::s7
