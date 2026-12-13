#pragma once

#include <lispb/cpp/nodes.h>
namespace lispb::cpp::detail {

struct LoweredSoa {
    Nodes header;
    Nodes source;
};

} // namespace lispb::cpp::detail
