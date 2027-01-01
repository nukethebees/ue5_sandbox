#pragma once

#include <bee/cpp/node_kind.h>

#include <cstdint>

namespace bee::cpp {

struct NodeId {
    static constexpr std::uint32_t index_mask{0x00ffffffu};
    static constexpr std::uint32_t kind_shift{24};

    std::uint32_t value{};
    auto kind() const -> NodeKind { return static_cast<NodeKind>(value >> kind_shift); }
    auto index() const -> std::uint32_t { return value & index_mask; }
    auto operator==(NodeId const&) const -> bool = default;
};

} // namespace bee::cpp
