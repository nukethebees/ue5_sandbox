#pragma once
#include <lispb/cpp/indices.h>
#include <lispb/indices.h>

#include <vector>
namespace lispb::cpp::ir {
struct ValueTemplateParameters {
    std::vector<CppTypeId> type;
    std::vector<StringId> name;
};
}
