#pragma once

namespace lispb::detail {
template <typename... Columns>
void append_defaults(Columns&... columns) {
    (columns.emplace_back(), ...);
}
}
