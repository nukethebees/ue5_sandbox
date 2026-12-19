#pragma once
#include <lispb/indices.h>

#include <vector>
namespace lispb::cpp::ir {
struct TypeTemplateParameters {
    std::vector<StringId> name;
};
}
