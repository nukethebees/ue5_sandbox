#pragma once
#include <lispb/form_builder.h>
#include <lispb/sexpr_ir.h>

#include <initializer_list>

namespace lispb {
template <Serialized T>
auto SExprIR::form(T head, std::initializer_list<Expr> positional) -> FormBuilder {
    return form(to_serialized_string(head), positional);
}
}
