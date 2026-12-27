#include "UnifiedPacked.h"

#include <cstddef>
#include <cstdint>
#include <type_traits>

using codegen_compile_fixture::unified::EntityId;
using codegen_compile_fixture::unified::NestedId;
using codegen_compile_fixture::unified::Selection;

static_assert(ioj::valid_packed_value_layout<NestedId>());
static_assert(ioj::valid_packed_value_layout<Selection>());
static_assert(!std::is_default_constructible_v<Selection>);
static_assert(Selection::from_raw(0x2ffffffffULL).raw_value() == 0x2ffffffffULL);

extern "C" auto packed_nested_index(NestedId value) -> std::uint32_t {
    return value.target_index();
}

extern "C" auto handwritten_nested_index(std::uint64_t value) -> std::uint32_t {
    return static_cast<std::uint32_t>((value >> 8) & 0xffffff);
}

extern "C" auto packed_set_nested_index(NestedId value, std::uint32_t index) -> std::uint64_t {
    value.set_target_index(index);
    return value.raw_value();
}

extern "C" auto handwritten_set_nested_index(std::uint64_t value, std::uint32_t index)
    -> std::uint64_t {
    return (value & ~(0xffffffULL << 8)) | ((std::uint64_t{index} & 0xffffff) << 8);
}

extern "C" auto packed_first_index(Selection value) -> std::uint32_t {
    return value.first().index();
}

extern "C" auto handwritten_first_index(std::uint64_t value) -> std::uint32_t {
    return static_cast<std::uint32_t>(value & 0xffffff);
}

extern "C" auto packed_make_first(EntityId target) -> std::uint64_t {
    return Selection::make_first(target).raw_value();
}

extern "C" auto handwritten_make_first(std::uint32_t target) -> std::uint64_t {
    return (std::uint64_t{2} << 32) | target;
}

extern "C" auto packed_sum_nested_indices(NestedId const* values, std::size_t count)
    -> std::uint64_t {
    std::uint64_t sum{};
    for (std::size_t i{}; i < count; ++i) {
        sum += values[i].target_index();
    }
    return sum;
}

extern "C" auto handwritten_sum_nested_indices(std::uint64_t const* values, std::size_t count)
    -> std::uint64_t {
    std::uint64_t sum{};
    for (std::size_t i{}; i < count; ++i) {
        sum += (values[i] >> 8) & 0xffffff;
    }
    return sum;
}
