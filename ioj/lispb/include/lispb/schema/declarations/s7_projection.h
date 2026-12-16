#pragma once

#include <lispb/indices.h>
#include <lispb/schema/declarations/schema_range.h>

#include <cstdint>

namespace lispb {

struct S7Projection {
    StringId tag;
    std::uint8_t positional{};
    std::uint8_t constructor{true};
    std::uint8_t writer{};
    SchemaRange<StringId> reader_includes;
    SchemaRange<StringId> writer_includes;
};

}
