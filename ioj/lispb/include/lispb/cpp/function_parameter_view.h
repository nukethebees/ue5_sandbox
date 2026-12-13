#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

namespace lispb::cpp {

struct FunctionParameterView {
    CppTypeId type{};
    StringId name{};
    Syntax default_value{};
};

}
