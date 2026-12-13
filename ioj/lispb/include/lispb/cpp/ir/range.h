#pragma once

#include <cstdint>

namespace lispb::cpp::ir {

struct Range {
    std::uint32_t begin{};
    std::uint32_t count{};
};

} // namespace lispb::cpp::ir
