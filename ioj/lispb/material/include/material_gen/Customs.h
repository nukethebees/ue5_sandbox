#pragma once

#include <lispb/indices.h>

#include <cstdint>
#include <vector>
namespace material_synth {

struct Customs {
    std::vector<lispb::StringId> descriptions;
    std::vector<lispb::StringId> code;
    std::vector<std::uint32_t> input_name_offsets;
};

}
