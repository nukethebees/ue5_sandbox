#include "SandboxEditor/levels/S7SceneActors.h"
#include <ioj/enum_traits.h>
#include <ioj/levels/entity_archetype.h>

#include <algorithm>

namespace ioj::editor {

static_assert(std::ranges::is_permutation(SceneActors::archetypes,
                                          EnumTraits<levels::EntityArchetype>::values),
              "Map each scene archetype to exactly one editor actor type.");

}
