#pragma once

#include <ioj/virtual_array.h>

#include <expected>
#include <string>
#include <string_view>

namespace ioj::levels {
class LevelDefinition;
using LevelCompilationErrors = VirtualArray<std::string>;

inline auto compilation_error(std::string_view message) -> LevelCompilationErrors {
    LevelCompilationErrors errors;
    errors.emplace_back(message);
    return errors;
}
}
namespace ioj::sim {
using LevelSimulationValidationResult = std::expected<void, levels::LevelCompilationErrors>;

auto validate_playable_level(levels::LevelDefinition const& definition)
    -> LevelSimulationValidationResult;
}
