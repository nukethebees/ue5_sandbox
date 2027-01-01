#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/indices.h>
#include <bee/cpp/syntax.h>
#include <bee/indices.h>

namespace bee::cpp::ir {

struct ConstexprMembers {
    ioj::VirtualArray<CppTypeId> type;
    ioj::VirtualArray<StringId> name;
    ioj::VirtualArray<Syntax> initializer;
};

}
