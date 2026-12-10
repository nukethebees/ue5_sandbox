#pragma once

#include <lispb/indices.h>
#include <lispb/slate/alignment_kind.h>

namespace lispb::slate {

struct Alignment {
    lispb::StringId parameter{};
    AlignmentKind kind{};
};

}
