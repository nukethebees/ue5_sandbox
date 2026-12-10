#pragma once

#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/registered_types.h>
#include <lispb/strings.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>

namespace lispb {

// Keep stores at stable addresses while a compiler or editable document owns their handles.
struct CompilerStorage {
    CompilerStorage() = default;
    CompilerStorage(CompilerStorage const&) = delete;
    CompilerStorage(CompilerStorage&&) = delete;
    auto operator=(CompilerStorage const&) -> CompilerStorage& = delete;
    auto operator=(CompilerStorage&&) -> CompilerStorage& = delete;

    Strings strings;
    Diagnostics diagnostics{strings};
    codegen::Declarations declarations{strings};
    lispb::Sources sources{strings, diagnostics};
    lispb::Syntax syntax{strings, sources};
    codegen::CppTypes cpp_types{strings};
    codegen::RegisteredTypes registered_types{cpp_types, declarations};
};

} // namespace lispb
