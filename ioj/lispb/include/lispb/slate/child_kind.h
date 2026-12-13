#pragma once

#include <cstdint>
namespace lispb::slate {

enum class ChildKind : std::uint8_t { none, widget, box, existing, call };

}
