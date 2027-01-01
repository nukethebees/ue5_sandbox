#pragma once

#include <bee/cpp/type_destination.h>

#include <span>
#include <string>
#include <vector>

namespace bee::cpp {
struct RenderContext {
    std::span<std::vector<std::string> const> include_groups;
    TypeDestination return_destination{};
};
}
