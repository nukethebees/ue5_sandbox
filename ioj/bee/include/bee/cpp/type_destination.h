#pragma once

#include <bee/cpp/environment_id.h>
#include <bee/cpp/indices.h>

namespace bee::cpp {
struct TypeDestination {
    CppTypeId type{};
    EnvironmentId scope{};
};
}
