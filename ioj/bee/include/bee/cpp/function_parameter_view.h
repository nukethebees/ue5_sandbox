#pragma once

#include <bee/cpp/indices.h>
#include <bee/indices.h>

namespace bee::cpp {

struct FunctionParameterView {
    CppTypeId type{};
    StringId name{};
};

}
