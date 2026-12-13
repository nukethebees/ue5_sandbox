#pragma once
#include <cstdint>
namespace lispb::cpp {
enum class TemplateKind : std::uint8_t {
    invalid,
    parameters,
    explicit_specialization,
    authored_raw
};
}
