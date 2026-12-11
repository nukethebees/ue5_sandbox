#pragma once

#if defined(IOJ_WITH_TRACY)
#include <tracy/Tracy.hpp>
#define SANDBOX_PROFILE_SCOPE(name_literal) \
    ZoneNamedN(TracyConcat(sandbox_profile_zone_, __LINE__), name_literal, true)
#else
#define SANDBOX_PROFILE_SCOPE(name_literal) static_cast<void>(0)
#endif
