#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/indices.h>
#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

namespace lispb::cpp::ir {

struct ConstexprMembers {
    ioj::VirtualArray<CppTypeId> type;
    ioj::VirtualArray<StringId> name;
    ioj::VirtualArray<Syntax> initializer;
};

}
