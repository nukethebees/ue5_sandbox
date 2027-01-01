#include "level_processing.h"

#include <ioj/levels/identifiers.h>
#include <ioj/virtual_array.h>

#include <utility>

namespace ioj::levels::authoring {
auto detail::process_level(LevelInput input) -> LevelDefinition {
    VirtualArray<LevelId> unlocks;
    for (auto& criterion : input.unlock) {
        unlocks.push_back(std::move(criterion.level_id));
    }

    return LevelDefinition{std::move(input.id),
                           std::move(unlocks),
                           std::move(input.player),
                           std::move(input.camera),
                           std::move(input.logic),
                           std::move(input.entities),
                           std::move(input.mines),
                           std::move(input.minefields),
                           std::move(input.settings)};
}

}
