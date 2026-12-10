#pragma once

#include <lispb/indices.h>

#include <vector>
namespace lispb::slate {

struct LocalizedValues {
    std::vector<lispb::StringId> contexts;
    std::vector<lispb::StringId> keys;
    std::vector<lispb::StringId> text;
};

}
