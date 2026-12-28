#pragma once

#include <lispb/indices.h>
#include <lispb/packed_integer_value.h>
#include <lispb/semantic_range.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace lispb {

struct NamedCode {
    StringId name;
    PackedIntegerValue value;
};

struct IntegerScalars {
    auto contains(TypeId type, PackedIntegerValue value) const -> bool {
        auto const row{type.integer_scalar().value()};
        return (minimum_value[row] <= value && value <= maximum_value[row]) ||
               std::ranges::contains(named_codes[row], value, &NamedCode::value);
    }

    std::vector<TypeId> base_types;
    std::vector<PackedIntegerValue> minimum_value;
    std::vector<PackedIntegerValue> maximum_value;
    ListColumn<NamedCode> named_codes;
    std::vector<std::uint8_t> covers_encoding;
};

}
