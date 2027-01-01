#pragma once
#include <ioj/index_span.h>

#include <bee/cpp/cpp_type_form.h>
#include <bee/cpp/indices.h>
#include <bee/cpp/name_origin.h>
#include <bee/cpp/syntax.h>
#include <bee/indices.h>

namespace bee::cpp {
struct CppTypeShape {
    CppTypeForm form{CppTypeForm::raw};
    ioj::IndexSpan parts{};
    NameOrigin origin{NameOrigin::enclosing};
    Syntax operand{};
    CppTypeId owner{};
    StringId member{};
    CppTypeId initializer_element_type{};
    CppTypeId unqualified_type{};
};
}
