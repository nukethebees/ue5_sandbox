#pragma once

#include <lispb/slate/alignment.h>
#include <lispb/slate/child_id.h>
#include <lispb/slate/value_id.h>

#include <cstdint>
#include <vector>
namespace lispb::slate {

struct BoxSlots {
    std::vector<std::uint8_t> fill;
    std::vector<ValueId> weights;
    std::vector<ValueId> padding;
    std::vector<Alignment> horizontal;
    std::vector<Alignment> vertical;
    std::vector<ChildId> children;
};

}
