#pragma once

#include <cstdint>

namespace bee::cpp {
enum class CppTypeForm : std::uint8_t { raw, named, composed, decltype_, template_id, nested };
}
