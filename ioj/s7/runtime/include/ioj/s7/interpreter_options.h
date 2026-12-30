#pragma once

#include <optional>
#include <string_view>

namespace ioj::s7 {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct ModuleInput {
    std::string_view path;
    std::optional<std::string_view> draft{};
    bool imported{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct InterpreterOptions {
    std::optional<std::string_view> script_library_root_utf8{};
    // Borrow for the interpreter lifetime. A completed import sets imported, even without a draft.
    ModuleInput* module_input{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
