#include <ioj/enum_traits.h>
#include <ioj/levels/team.h>
#include <ioj/team_array.h>

#include <limits>

namespace ioj {

static_assert(enum_count<Team>() <= std::numeric_limits<TeamCount>::max());

}
