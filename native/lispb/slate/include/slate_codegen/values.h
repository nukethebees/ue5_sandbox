#pragma once

#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>

#include <vector>
namespace slate_codegen::detail {

struct Values {
    std::vector<lispb::SignedMagnitude> integers;
    std::vector<float> singles;
    std::vector<double> numbers;
    std::vector<std::uint8_t> booleans;
    std::vector<lispb::StringId> text;
};

}
