#pragma once

#include <lispb/cpp/environment_id.h>
#include <lispb/cpp/indices.h>

namespace lispb::cpp {
struct TypeDestination {
    CppTypeId type{};
    EnvironmentId scope{};
};
}
