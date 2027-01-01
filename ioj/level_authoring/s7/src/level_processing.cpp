#include "level_processing.h"

#include <utility>

namespace ioj::levels::authoring {
auto detail::process_level(LevelInput input) -> LevelDefinition {
    return LevelDefinition{std::move(input.id),
                           std::move(input.player),
                           std::move(input.camera),
                           std::move(input.logic),
                           std::move(input.entities),
                           std::move(input.mines),
                           std::move(input.minefields),
                           std::move(input.settings)};
}

}
