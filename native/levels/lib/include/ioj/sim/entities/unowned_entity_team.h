#pragma once

#include <ioj/levels/team.h>

namespace ioj::sim {
// Reserved three-bit value in packed lookup handles, outside the playable faction range.
inline constexpr Team unowned_entity_team{static_cast<Team>(7)};
}
