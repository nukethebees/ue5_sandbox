#include "ioj/levels/team.h"
#include "SpaceGamePresentation/entities/TestTeam.h"
#include "SpaceGamePresentation/entities/TestTeamConversion.h"

namespace ioj {

static_assert(static_cast<int>(ETestTeam::White) == static_cast<int>(::ioj::Team::White));
static_assert(static_cast<int>(ETestTeam::Red) == static_cast<int>(::ioj::Team::Red));
static_assert(static_cast<int>(ETestTeam::Green) == static_cast<int>(::ioj::Team::Green));
static_assert(static_cast<int>(ETestTeam::Blue) == static_cast<int>(::ioj::Team::Blue));
static_assert(static_cast<int>(ETestTeam::Magenta) == static_cast<int>(::ioj::Team::Magenta));
static_assert(static_cast<int>(ETestTeam::Yellow) == static_cast<int>(::ioj::Team::Yellow));

}
