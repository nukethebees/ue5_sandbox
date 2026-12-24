#include <ioj/gfx/explosion_configuration.h>
#include <ioj/gfx/explosion_spawn.h>

#include <cstddef>
#include <type_traits>

namespace ioj {

static_assert(sizeof(ExplosionConfiguration) == 48 &&
              std::is_trivially_copyable_v<ExplosionConfiguration>);
static_assert(offsetof(ExplosionConfiguration, colour) == 16);
static_assert(offsetof(ExplosionConfiguration, glare_strength) == 32);

static_assert(sizeof(ExplosionSpawn) == 16 && std::is_trivially_copyable_v<ExplosionSpawn>);

}
