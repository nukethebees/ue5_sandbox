#include <lispb/cpp/environments.h>

#include <ioj/expected.h>

#include <lispb/diagnostics.h>

#include <cassert>

namespace lispb::cpp {

Environments::Environments() {
    clear();
}
void Environments::clear() {
    parents_.clear();
    kinds_.clear();
    symbols_.clear();
    bindings_complete_.clear();
    external_declaration_count_ = 0;
    parents_.emplace_back();
    kinds_.push_back(EnvironmentKind::global);
    symbols_.emplace_back();
    bindings_complete_.push_back(true);
}

auto Environments::index(EnvironmentId environment) const -> std::size_t {
    assert(!environment.is_null() && environment.value < parents_.size());
    return environment.value;
}
auto Environments::append(Diagnostics& diagnostics, EnvironmentId parent, EnvironmentKind kind)
    -> ErrorOr<EnvironmentId> {
    using Result = ErrorOr<EnvironmentId>;

    (void)index(parent);
    assert(kind != EnvironmentKind::global);
    if (parents_.size() == EnvironmentId::null_value) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::cpp_environment_id_capacity_exceeded>({}));
    }

    EnvironmentId const result{static_cast<std::uint16_t>(parents_.size())};
    parents_.push_back(parent);
    kinds_.push_back(kind);
    symbols_.emplace_back();
    bindings_complete_.push_back(true);
    return ioj::ok<Result>(result);
}
auto Environments::parent(EnvironmentId environment) const -> EnvironmentId {
    return parents_[index(environment)];
}
auto Environments::kind(EnvironmentId environment) const -> EnvironmentKind {
    return kinds_[index(environment)];
}
auto Environments::symbols(EnvironmentId environment) const -> SymbolTable const& {
    return symbols_[index(environment)];
}
void Environments::mark_unknown(EnvironmentId environment) {
    bindings_complete_[index(environment)] = false;
}

auto Environments::declare(EnvironmentId environment,
                           StringId name,
                           CppDeclarationId declaration,
                           EnvironmentId introduced_scope,
                           CppTypeId aliased_type) -> SymbolBinding {
    return bind(environment,
                name,
                {.declaration = declaration,
                 .declaring_scope = environment,
                 .introduced_scope = introduced_scope,
                 .aliased_type = aliased_type});
}
auto Environments::bind(EnvironmentId environment, StringId name, SymbolBinding symbol)
    -> SymbolBinding {
    assert(name.value != 0 && !symbol.declaration.is_null());
    auto& table{symbols_[index(environment)]};
    auto const [entry, inserted]{table.try_emplace(name, symbol)};
    if (!inserted) {
        auto& existing{entry->second};
        existing.flags.set_overloaded(
            existing.flags.overloaded() || symbol.flags.overloaded() ||
            (existing.declaration.kind() == CppDeclarationKind::function &&
             symbol.declaration.kind() == CppDeclarationKind::function &&
             !existing.same_declaration(symbol)));
    }
    if (!inserted && !symbol.introduced_scope.is_null()) {
        assert(entry->second.introduced_scope.is_null() ||
               entry->second.introduced_scope == symbol.introduced_scope);
        entry->second.introduced_scope = symbol.introduced_scope;
    }
    return entry->second;
}
auto Environments::find_local(EnvironmentId environment, StringId name) const -> SymbolBinding {
    auto const& table{symbols(environment)};
    auto const found{table.find(name)};
    return found == table.end() ? SymbolBinding{} : found->second;
}
auto Environments::named(Diagnostics& diagnostics,
                         EnvironmentId parent,
                         EnvironmentKind kind,
                         StringId name,
                         CppDeclarationId declaration) -> ErrorOr<EnvironmentId> {
    using Result = ErrorOr<EnvironmentId>;

    auto const existing{find_local(parent, name)};
    if (!existing.introduced_scope.is_null()) {
        return ioj::ok<Result>(existing.introduced_scope);
    }

    auto introduced_scope_result{append(diagnostics, parent, kind)};
    if (!introduced_scope_result) {
        return ioj::err<Result>(introduced_scope_result.error());
    }
    auto const introduced_scope{(*introduced_scope_result)};
    if (declaration.is_null()) {
        declaration = CppDeclarationId{introduced_scope};
    }
    declare(parent, name, declaration, introduced_scope);
    return ioj::ok<Result>(introduced_scope);
}
void Environments::import_symbols(EnvironmentId destination, EnvironmentId source) {
    assert(destination != source);
    auto& table{symbols_[index(destination)]};
    for (auto const& [name, symbol] : symbols(source)) {
        auto const [entry, inserted]{table.emplace(name, symbol)};
        if (!inserted && !entry->second.same_declaration(symbol)) {
            entry->second.flags.set_ambiguous(true);
        }
    }
    if (!bindings_complete_[index(source)]) {
        mark_unknown(destination);
    }
}

auto Environments::lookup_local(EnvironmentId environment, StringId name) const -> SymbolLookup {
    auto const symbol{find_local(environment, name)};
    if (symbol.declaration.is_null()) {
        return {.status = bindings_complete_[index(environment)] ? LookupStatus::missing
                                                                 : LookupStatus::unknown};
    }
    if (symbol.flags.ambiguous()) {
        return {.status = LookupStatus::unknown};
    }
    return {.status = LookupStatus::found, .symbol = symbol};
}
auto Environments::lookup(EnvironmentId environment, std::span<StringId const> name) const
    -> SymbolLookup {
    assert(!name.empty());
    SymbolLookup result;
    for (auto current{environment}; !current.is_null(); current = parent(current)) {
        result = lookup_local(current, name.front());
        if (result.status != LookupStatus::missing) {
            break;
        }
    }
    auto const count{name.size()};
    for (std::size_t component{1}; component < count && result.status == LookupStatus::found;
         ++component) {
        if (result.symbol.introduced_scope.is_null()) {
            return {};
        }
        result = lookup_local(result.symbol.introduced_scope, name[component]);
    }
    return result;
}
auto Environments::reference(Diagnostics& diagnostics,
                             EnvironmentId environment,
                             std::span<StringId const> name) -> ErrorOr<SymbolBinding> {
    using Result = ErrorOr<SymbolBinding>;

    assert(!name.empty());
    auto const count{name.size()};
    for (std::size_t component{}; component + 1 < count; ++component) {
        auto named_result{
            named(diagnostics, environment, EnvironmentKind::external, name[component])};
        if (!named_result) {
            return ioj::err<Result>(named_result.error());
        }
        environment = (*named_result);
    }
    auto const existing{find_local(environment, name.back())};
    if (!existing.declaration.is_null()) {
        return ioj::ok<Result>(existing);
    }
    if (external_declaration_count_ == 0x01000000U) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::cpp_external_declaration_id_capacity_exceeded>({}));
    }

    auto const declaration{CppDeclarationId{ExternalDeclarationId{external_declaration_count_++}}};
    return ioj::ok<Result>(declare(environment, name.back(), declaration));
}
auto Environments::find_environment(EnvironmentId environment, std::span<StringId const> name) const
    -> EnvironmentId {
    assert(!name.empty());
    SymbolBinding result;
    for (auto current{environment}; !current.is_null(); current = parent(current)) {
        result = find_local(current, name.front());
        if (!result.declaration.is_null()) {
            break;
        }
    }
    auto const count{name.size()};
    for (std::size_t component{1}; component < count; ++component) {
        if (result.introduced_scope.is_null()) {
            return {};
        }
        result = find_local(result.introduced_scope, name[component]);
    }
    return result.introduced_scope;
}

}
