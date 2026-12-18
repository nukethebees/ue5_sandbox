#pragma once
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/forms.h>
#include <lispb/macro_expansions.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/tokens.h>

#include <format>
#include <source_location>
#include <stdexcept>
#include <utility>
namespace lispb {
template <typename T>
auto require_success(Diagnostics const& diagnostics,
                     ErrorOr<T> result,
                     std::source_location location = std::source_location::current()) -> T {
    if (!result) {
        throw std::runtime_error{std::format("{}:{}: {}",
                                             location.file_name(),
                                             location.line(),
                                             diagnostics.message(result.error()))};
    }
    return std::move(*result);
}

struct TestContext {
    Strings strings;
    Diagnostics diagnostics{strings};
    Sources sources{strings};
    MacroExpansions expansions;
    Tokens tokens;
    Forms forms;
    cpp::CppTypes types{strings};
    cpp::CppIR ir{strings, types};
};
}
