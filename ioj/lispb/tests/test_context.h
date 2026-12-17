#pragma once
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/registered_types.h>
#include <lispb/strings.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>
namespace lispb {
struct TestContext {
    Strings strings;
    Diagnostics diagnostics{strings};
    Sources sources{strings};
    Tokens tokens;
    Forms forms;
    Declarations declarations{strings};
    cpp::CppTypes cpp_types{strings};
    RegisteredTypes registered_types{cpp_types, declarations};
    cpp::CppIR ir{strings, cpp_types};
};
}
