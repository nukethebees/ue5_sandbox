#pragma once

#include "ioj/levels/authoring/input_readers.h"
#include "ioj/levels/authoring/level_inputs.h"
#include "ioj/levels/entity_spawn_definition_reader.h"
#include "ioj/levels/mine_placements_reader.h"
#include "ioj/s7/field_constraints.h"
#include "ioj/s7/record_reader.h"

#include <array>
#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<levels::authoring::LevelInput> : RecordReader<levels::authoring::LevelInput> {
    static constexpr std::array<std::size_t, 1> allows_none{5U};
    template <std::size_t I>
    static void checks(auto&& check) {
        if constexpr (I == 3U) {
            check(ioj::s7::constraints::finite);
        }
    }
};
} // namespace ioj::s7
