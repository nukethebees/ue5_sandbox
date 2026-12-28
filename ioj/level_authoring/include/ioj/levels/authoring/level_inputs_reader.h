#pragma once

#include "ioj/levels/authoring/input_readers.h"
#include "ioj/levels/authoring/level_inputs.h"
#include "ioj/levels/entity_spawn_definition_reader.h"
#include "ioj/s7/record_reader.h"

#include <array>
#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<levels::authoring::LevelInput> : RecordReader<levels::authoring::LevelInput> {
    static constexpr std::array<std::size_t, 1> allows_none{5U};
};
} // namespace ioj::s7
