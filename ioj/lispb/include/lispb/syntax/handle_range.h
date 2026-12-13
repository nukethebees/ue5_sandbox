#pragma once

#include <cstdint>
namespace lispb {

struct HandleRange {
    std::uint32_t offset{};
    std::uint32_t count{};
};

}
