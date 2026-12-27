#pragma once

#include "gc_protection.h"
#include "script_loader.h"
#include <ioj/s7/ast_diagnostic.h>
#include <ioj/s7/interpreter_options.h>
#include <ioj/s7/sources.h>

#include <s7.h>

#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ioj::s7::detail {
[[nodiscard]] auto prepare_loader_factory(s7_scheme* scheme) -> s7_pointer;

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
// The runtime and loader outlive the private Scheme closure that captures this instance.
// Serialize evaluation and destruction of each interpreter.
class ScriptBindings {
  public:
    using Resolution = std::expected<s7_pointer, AstDiagnostic>;

    ScriptBindings(s7_scheme* scheme, ScriptLoader& loader, InterpreterOptions options);
    ScriptBindings(ScriptBindings const&) = delete;
    auto operator=(ScriptBindings const&) -> ScriptBindings& = delete;

    void install(s7_pointer factory);
    auto import_value(S7Sources& sources,
                      std::string_view directory,
                      std::string_view path,
                      char const* export_name,
                      S7FileIndex* source) -> Resolution;
    auto import_source_value(S7Sources& sources,
                             std::string_view source,
                             std::string_view label,
                             char const* export_name) -> Resolution;
  private:
    static auto context(s7_pointer arguments) -> ScriptBindings&;
    static auto resolve_callback(s7_scheme* scheme, s7_pointer arguments) -> s7_pointer;
    static auto complete_callback(s7_scheme* scheme, s7_pointer arguments) -> s7_pointer;
    static auto abort_callback(s7_scheme* scheme, s7_pointer arguments) -> s7_pointer;
    auto resolve(S7Sources& sources,
                 std::string_view directory,
                 std::string_view path,
                 S7FileIndex* source) -> Resolution;
    auto make_resolution(std::string_view label,
                         std::string_view source,
                         LoadToken load,
                         S7FileIndex index) -> s7_pointer;
    auto import_resolved(S7Sources& sources, Resolution value, char const* export_name)
        -> Resolution;

    struct CachedModule {
        CachedModule(s7_scheme* scheme, s7_pointer value, S7FileIndex index)
            : exports{scheme, value}
            , source{index} {}
        GcProtection exports;
        S7FileIndex source;
    };

    std::map<std::string, CachedModule> modules_;
    s7_scheme* scheme_;
    ScriptLoader& loader_;
    InterpreterOptions options_;
    std::optional<GcProtection> import_export_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
