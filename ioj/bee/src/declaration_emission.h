#pragma once

#include <bee/cpp/indices.h>
#include <bee/cpp/nodes.h>

namespace bee::cpp::detail {

struct DeclarationEmission {
    Nodes header_prefix;
    Nodes header;
    Nodes header_immediate_global;
    Nodes header_global;
    Nodes static_checks;
};

}
