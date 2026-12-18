#pragma once

#include <cstdint>

namespace lispb {

enum class SourceFileState : std::uint8_t { stale, current, overlay };

}
