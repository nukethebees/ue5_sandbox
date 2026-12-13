#pragma once

#include <cstdint>
namespace lispb {

struct TokenRange {
    std::uint32_t offset{};
    std::uint32_t count{};
};

}
