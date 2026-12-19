#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/nodes.h>

namespace lispb::cpp::detail {

struct DeclarationEmission {
    Nodes header_prefix;
    Nodes header;
    Nodes header_immediate_global;
    Nodes header_global;
    Nodes reader_declarations;
};

}
