#pragma once
#include <bee/cpp/indices.h>
#include <bee/indices.h>

namespace bee::cpp {
// Compose generated type syntax without flattening references to other types.
struct CppTypePart {
    StringId text{};
    CppTypeId type{};

    auto operator==(CppTypePart const&) const -> bool = default;
};
}
