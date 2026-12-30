#pragma once

#include "active_load.h"
#include "gc_protection.h"
#include "load_token.h"
#include <ioj/file_manager.h>
#include <ioj/frame_array.h>
#include <ioj/s7/ast_diagnostic.h>
#include <ioj/s7/interpreter_options.h>
#include <ioj/s7/sources.h>
#include <ioj/virtual_array.h>

#include <s7.h>

#include <expected>
#include <optional>
#include <string_view>

namespace ioj::s7::detail {
[[nodiscard]] auto prepare_loader_factory(s7_scheme* scheme) -> s7_pointer;

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
// The runtime outlives the private Scheme closure that captures this instance.
// Serialize evaluation and destruction of each interpreter.
class ScriptBindings {
  public:
    using Resolution = std::expected<s7_pointer, AstDiagnostic>;

    ScriptBindings(s7_scheme* scheme, InterpreterOptions options);
    ScriptBindings(ScriptBindings const&) = delete;
    auto operator=(ScriptBindings const&) -> ScriptBindings& = delete;

    void evaluation_ended() noexcept;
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
    auto finish_load(LoadToken token) -> ActiveLoad;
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
                         S7FileIndex index,
                         FileId file,
                         ModuleMatch match) -> Resolution;
    auto import_resolved(S7Sources& sources, Resolution value, char const* export_name)
        -> Resolution;

    struct CachedModule {
        CachedModule(s7_scheme* scheme, s7_pointer value, S7FileIndex index, FileId id)
            : exports{scheme, value}
            , source{index}
            , file{id} {}
        GcProtection exports;
        S7FileIndex source;
        FileId file;
    };

    VirtualArray<CachedModule> modules_;
    s7_scheme* scheme_;
    FrameArray<ActiveLoad> active_loads_;
    LoadToken next_token_{1};
    FileManager configuration_;
    FileId library_root_;
    ModuleInput* module_input_;
    std::optional<FileIdentity> module_identity_;
    std::optional<GcProtection> import_export_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
