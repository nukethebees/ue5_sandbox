#pragma once
#include <lispb/cpp/cpp_type_form.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/ir/range.h>
#include <lispb/cpp/name_origin.h>
#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

namespace lispb::codegen {
struct CppTypeShape {
    CppTypeForm form{CppTypeForm::raw};
    ir::Range parts{};
    NameOrigin origin{NameOrigin::enclosing};
    Syntax operand{};
    CppTypeId owner{};
    StringId member{};
    CppTypeId initializer_element_type{};
    CppTypeId unqualified_type{};
};
}
