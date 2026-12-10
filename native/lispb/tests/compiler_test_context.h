#pragma once

#include <lispb/compiler_storage.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/strings.h>

namespace lispb::codegen {

struct CompilerTestContext {
    CompilerStorage storage;
    CppIR ir{storage.strings, storage.cpp_types};
};

}
