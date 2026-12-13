#pragma once

#if defined(IOJ_WITH_TRACY)
#include <tracy/Tracy.hpp>
#define SANDBOX_PROFILE_SCOPE(name_literal) ZoneScopedN(name_literal)
#else
#define SANDBOX_PROFILE_SCOPE(name_literal) static_cast<void>(0)
#endif
