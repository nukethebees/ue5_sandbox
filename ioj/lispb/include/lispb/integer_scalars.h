#pragma once

#include <lispb/indices.h>
#include <lispb/packed_integer_value.h>
#include <lispb/semantic_range.h>

#include <cstdint>
#include <vector>

namespace lispb {

struct NamedCode {
    StringId name;
    PackedIntegerValue value;
};

struct IntegerScalars {
    std::vector<std::uint8_t> signedness;
    std::vector<PackedIntegerValue> minimum_value;
    std::vector<PackedIntegerValue> maximum_value;
    ListColumn<NamedCode> named_codes;
    std::vector<std::uint8_t> covers_encoding;
};

}
