#pragma once

#include <ioj/levels/level_definition.h>

#include <string>

namespace ioj {
struct AvailableLevel {
    levels::LevelDefinition definition;
    std::string source_path;
};
}
