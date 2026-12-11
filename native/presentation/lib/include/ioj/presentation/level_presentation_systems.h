#pragma once

#include <ioj/presentation/explosions.h>

#include <memory_resource>

namespace ioj::presentation {
struct LevelPresentationSystems {
    explicit LevelPresentationSystems(std::pmr::memory_resource& memory)
        : explosions{memory} {}

    Explosions explosions;
};
}
