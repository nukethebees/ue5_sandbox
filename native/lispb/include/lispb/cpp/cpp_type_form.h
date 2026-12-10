#pragma once

#include <cstdint>

namespace lispb::cpp {
enum class CppTypeForm : std::uint8_t {
    raw,
    named,
    composed,
    decltype_,
    template_id,
    nested,
    closure
};
}
