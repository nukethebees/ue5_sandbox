#pragma once

#include <lispb/indices.h>

#include <cstdint>

namespace lispb::cpp::detail {

enum class SoaReceiver : std::uint8_t { owner, const_view, mutable_view };

}
