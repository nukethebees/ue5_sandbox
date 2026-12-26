#pragma once

#include <cstdint>

namespace ioj::soa_fixture {
struct alignas(64) Aligned64 {
    explicit Aligned64(std::int32_t initial) noexcept
        : value{initial} {}

    std::int32_t value;
};

static_assert(alignof(Aligned64) == 64);
}
