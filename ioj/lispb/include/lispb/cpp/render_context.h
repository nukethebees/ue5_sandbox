#pragma once

#include <lispb/cpp/type_destination.h>

#include <span>
#include <string>
#include <vector>

namespace lispb::cpp {
struct RenderContext {
    std::span<std::vector<std::string> const> include_groups;
    TypeDestination return_destination{};
};
}
