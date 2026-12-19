#pragma once

#include "ioj/levels/authoring/identifier_reader.h"
#include "ioj/levels/entity_spawn_definition.h"
#include "ioj/s7/record_reader.h"

#include <array>
#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<levels::EntitySpawnDefinition> : RecordReader<levels::EntitySpawnDefinition> {
    static constexpr std::array<std::size_t, 1> allows_none{0U};
};
} // namespace ioj::s7
