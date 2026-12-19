#pragma once

#include <lispb/indices.h>

#include <cstdint>
#include <vector>

namespace lispb {

enum class ConstructorMode : std::uint8_t { inferred, all, named };

struct S7Projection {
    StringId tag;
    std::uint8_t positional{};
    std::uint8_t constructor{true};
    ConstructorMode constructor_mode{ConstructorMode::inferred};
    std::vector<StringId> constructor_names;
    std::vector<StringId> reader_includes;
};

}
