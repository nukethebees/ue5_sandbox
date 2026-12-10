#pragma once

#include <lispb/slate/value_kind.h>

#include <cstdint>
namespace lispb::slate {

struct ValueId {
    static constexpr std::uint32_t index_mask{0x00ffffffu};
    static constexpr std::uint32_t kind_shift{24};

    std::uint32_t value{};
    [[nodiscard]] auto kind() const -> ValueKind {
        return static_cast<ValueKind>(value >> kind_shift);
    }
    [[nodiscard]] auto index() const -> std::uint32_t { return value & index_mask; }
    explicit operator bool() const { return value != 0; }
};

}
