#pragma once

#include "ioj/levels/identifiers.h"
#include "ioj/s7/record_schema.h"

#include <array>
#include <string_view>
namespace ioj::levels::authoring {
struct UnlockInput {
    LevelId level_id{};
};
} // namespace ioj::levels::authoring
namespace ioj::s7 {
template <>
struct RecordSchema<levels::authoring::UnlockInput> {
    static constexpr std::string_view tag{"level-completed"};
    static constexpr std::array<std::string_view, 1> field_names{"level-id"};
    static constexpr bool positional{true};
};
} // namespace ioj::s7
