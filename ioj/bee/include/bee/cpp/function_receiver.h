#pragma once

#include <cstdint>

namespace bee::cpp {

enum class FunctionReceiver : std::uint8_t { unqualified, const_, static_ };

}
