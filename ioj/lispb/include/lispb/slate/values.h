#pragma once

#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>

#include <vector>
namespace lispb::slate {

struct Values {
    std::vector<lispb::SignedMagnitude> integers;
    std::vector<float> float32_values;
    std::vector<double> float64_values;
    std::vector<std::uint8_t> booleans;
    std::vector<lispb::StringId> text;
};

}
