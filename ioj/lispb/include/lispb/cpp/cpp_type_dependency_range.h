#pragma once

#include <cstdint>

namespace lispb::cpp {

struct CppTypeDependencyRange {
    std::uint32_t begin{};
    std::uint32_t count{};
};

} // namespace lispb::cpp
