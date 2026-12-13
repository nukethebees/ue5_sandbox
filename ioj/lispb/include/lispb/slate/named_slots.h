#pragma once

#include <lispb/indices.h>
#include <lispb/slate/child_id.h>

#include <vector>
namespace lispb::slate {

struct NamedSlots {
    std::vector<lispb::StringId> names;
    std::vector<ChildId> children;
};

}
