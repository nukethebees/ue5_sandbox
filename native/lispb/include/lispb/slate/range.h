#pragma once

#include <cstdint>
namespace lispb::slate {

struct Range {
    std::uint32_t begin{};
    std::uint32_t count{};
};

}
