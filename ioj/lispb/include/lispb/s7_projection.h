#pragma once

#include <lispb/indices.h>

#include <cstdint>
#include <vector>

namespace lispb {

struct S7Projection {
    StringId tag;
    std::uint8_t positional{};
    std::uint8_t constructor{true};
    std::vector<StringId> reader_includes;
};

}
