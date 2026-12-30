#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/environment_id.h>
#include <lispb/cpp/environment_kind.h>
#include <lispb/cpp/symbol_binding.h>
#include <lispb/cpp/symbol_lookup.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>

namespace lispb::cpp {

class Environments {
  public:
    using SymbolTable = std::unordered_map<StringId, SymbolBinding>;

    Environments();
    void clear();
    auto global() const -> EnvironmentId { return EnvironmentId{0}; }
    auto size() const -> std::size_t { return parents_.size(); }

    // Require valid parent/row IDs. Only the global environment has a null parent.
    // Report a diagnostic when the 16-bit environment ID space is exhausted.
    auto append(Diagnostics& diagnostics, EnvironmentId parent, EnvironmentKind kind)
        -> ErrorOr<EnvironmentId>;
    auto parent(EnvironmentId environment) const -> EnvironmentId;
    auto kind(EnvironmentId environment) const -> EnvironmentKind;
    auto symbols(EnvironmentId environment) const -> SymbolTable const&;
    void mark_unknown(EnvironmentId environment);

    // Repeated declarations retain the first declaration's identity.
    auto declare(EnvironmentId environment,
                 StringId name,
                 CppDeclarationId declaration,
                 EnvironmentId introduced_scope = {},
                 CppTypeId aliased_type = {}) -> SymbolBinding;
    // Preserve declaration ownership for injected names.
    auto bind(EnvironmentId environment, StringId name, SymbolBinding symbol) -> SymbolBinding;
    auto named(Diagnostics& diagnostics,
               EnvironmentId parent,
               EnvironmentKind kind,
               StringId name,
               CppDeclarationId declaration = {}) -> ErrorOr<EnvironmentId>;

    // Search parents for the first component, then only its introduced scopes.
    // Missing and unknown results contain null handles.
    auto lookup(EnvironmentId environment, std::span<StringId const> name) const -> SymbolLookup;
    auto lookup_local(EnvironmentId environment, StringId name) const -> SymbolLookup;
    // Register names supplied by includes without claiming knowledge of their contents.
    // Allocate scopes only for qualifiers.
    auto reference(Diagnostics& diagnostics,
                   EnvironmentId environment,
                   std::span<StringId const> name) -> ErrorOr<SymbolBinding>;

  private:
    auto index(EnvironmentId environment) const -> std::uint32_t;
    auto find_local(EnvironmentId environment, StringId name) const -> SymbolBinding;

    ioj::VirtualArray<EnvironmentId> parents_;
    ioj::VirtualArray<EnvironmentKind> kinds_;
    ioj::VirtualArray<SymbolTable> symbols_;
    ioj::VirtualArray<bool> bindings_complete_;
    std::uint32_t external_declaration_count_{};
};

}
