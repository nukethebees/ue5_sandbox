#pragma once

#include <ioj/s7/reader.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <iterator>
#include <optional>
#include <type_traits>
#include <utility>

namespace ioj::s7 {
template <typename T>
auto take_field(std::optional<T>& staged) -> T {
    assert(staged);
    if constexpr (std::is_trivially_copy_constructible_v<T>) {
        return *staged;
    } else {
        return std::move(*staged);
    }
}

template <typename Record, std::size_t Index, bool Construct = false, typename T>
void read_record_field(DecodeContext context, T& destination) {
    if constexpr (requires { TypeReader<Record>::allows_none; }) {
        constexpr auto& fields{TypeReader<Record>::allows_none};
        if constexpr (std::ranges::find(fields, Index) != std::end(fields)) {
            auto const& ast{context.ast};
            if (ast.node(context.node).kind == NodeKind::Keyword &&
                ast.text(context.node) == "none") {
                if constexpr (Construct) {
                    destination.emplace();
                } else {
                    destination = T{};
                }
                return;
            }
        }
    }

    if constexpr (Construct) {
        read_field(context, destination);
    } else {
        decode_field(context, destination);
    }
}
}
