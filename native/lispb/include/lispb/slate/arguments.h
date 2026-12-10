#pragma once

#include <lispb/indices.h>
#include <lispb/slate/value_id.h>

#include <vector>
namespace lispb::slate {

struct Arguments {
    std::vector<lispb::StringId> names;
    std::vector<ValueId> values;
};

}
