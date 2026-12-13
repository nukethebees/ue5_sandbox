#pragma once
#include <lispb/cpp/indices.h>
#include <lispb/indices.h>

#include <cstdint>
#include <vector>
namespace lispb::cpp::ir {
struct TypeTemplateParameters {
    std::vector<StringId> name;
    std::vector<CppTypeId> default_type;
    std::vector<std::uint8_t> pack;
};
}
