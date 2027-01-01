#pragma once

#include <ioj/s7/node.h>
#include <ioj/s7/node_index.h>
#include <ioj/s7/ratio.h>
#include <ioj/string_storage.h>
#include <ioj/virtual_array.h>

#include <span>
#include <string_view>

namespace ioj::s7 {
// All ranges and indices belong to this object. Accessors require valid indices and kinds;
// their returned spans/views remain valid only until the owning storage is modified.
struct Ast {
    VirtualArray<Node> nodes{};
    VirtualArray<NodeIndex> child_indices{};
    StringStorage text_bytes{};
    VirtualArray<std::uint8_t> booleans{};
    VirtualArray<std::int64_t> integers{};
    VirtualArray<Ratio> ratios{};
    VirtualArray<double> reals{};
    NodeIndex root{};

    [[nodiscard]] auto node(NodeIndex index) const -> Node const&;
    [[nodiscard]] auto children(NodeIndex index) const -> std::span<NodeIndex const>;
    [[nodiscard]] auto text(NodeIndex index) const -> std::string_view;
    [[nodiscard]] auto boolean(NodeIndex index) const -> bool;
    [[nodiscard]] auto integer(NodeIndex index) const -> std::int64_t;
    [[nodiscard]] auto ratio(NodeIndex index) const -> Ratio;
    [[nodiscard]] auto real(NodeIndex index) const -> double;
};

}
