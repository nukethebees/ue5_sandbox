#pragma once
#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/cpp/function_exception_kind.h>
#include <lispb/cpp/function_flags.h>
#include <lispb/cpp/function_implementation_kind.h>
#include <lispb/cpp/function_kind.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

namespace lispb::cpp::ir {

struct Functions {
    ioj::VirtualArray<Syntax> name;
    ioj::VirtualArray<CppTypeId> return_type;
    ioj::VirtualArray<FunctionKind> kind;
    ioj::VirtualArray<ioj::IndexSpan> parameters;
    ioj::VirtualArray<FunctionImplementationKind> implementation;
    ioj::VirtualArray<ioj::IndexSpan> body;
    ioj::VirtualArray<ioj::IndexSpan> initializer_ranges;
    ioj::VirtualArray<FunctionExceptionKind> exception_kind;
    ioj::VirtualArray<FunctionReceiver> receiver;
    ioj::VirtualArray<FunctionFlags> flags;

    ioj::VirtualArray<StringId> initializer_members;
    ioj::VirtualArray<Syntax> initializer_values;
};

} // namespace lispb::cpp::ir
