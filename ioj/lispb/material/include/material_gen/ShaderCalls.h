#pragma once

#include <lispb/indices.h>

#include <cstdint>
#include <vector>
namespace material_synth {

struct ShaderCalls {
    std::vector<lispb::StringId> paths;
    std::vector<lispb::StringId> functions;
    std::vector<std::uint32_t> input_name_offsets;
};

}
