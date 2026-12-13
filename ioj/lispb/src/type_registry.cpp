#include <lispb/schema/declarations/type_registry.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/external_scalar_kind.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <format>
#include <stdexcept>
#include <string>
#include <utility>

namespace lispb {

auto TypeRegistry::operator=(TypeRegistry const& other) -> TypeRegistry& {
    assert(&registered == &other.registered);
    entries = other.entries;
    return *this;
}
auto TypeRegistry::operator=(TypeRegistry&& other) noexcept -> TypeRegistry& {
    assert(&registered == &other.registered);
    entries = std::move(other.entries);
    return *this;
}
auto TypeRegistry::find(std::string_view const name) const -> std::optional<RegisteredTypeId> {
    return find(cpp_types.strings().find(name));
}
auto TypeRegistry::find(StringId const name) const -> std::optional<RegisteredTypeId> {
    auto const found{std::ranges::lower_bound(entries, name, {}, &TypeBinding::name)};
    if (found == entries.end() || found->name != name) {
        return std::nullopt;
    }
    return found->type;
}
auto TypeRegistry::bind(StringId const name, RegisteredTypeId const type) -> bool {
    auto const position{std::ranges::lower_bound(entries, name, {}, &TypeBinding::name)};
    if (position != entries.end() && position->name == name) {
        return false;
    }
    entries.insert(position, TypeBinding{name, type});
    return true;
}
auto TypeRegistry::add(std::string_view const name,
                       cpp::CppTypeId const type,
                       ExternalScalarId const scalar) -> bool {
    return add(cpp_types.strings().intern(name), type, scalar);
}
auto TypeRegistry::add(StringId const name,
                       cpp::CppTypeId const type,
                       ExternalScalarId const scalar) -> bool {
    if (find(name)) {
        return false;
    }
    return bind(name, registered.append(type, scalar));
}
void TypeRegistry::clear() {
    entries.clear();
}

auto external_scalar_schema(TypeRegistry const& types, std::string_view const spelling)
    -> std::optional<ExternalScalarId> {
    auto const normalized{native_spelling(std::string{spelling})};
    std::optional<ExternalScalarId> result;
    for (auto const& [name, registered] : types.entries) {
        auto const row{types.registered.index(registered)};
        if (types.registered.semantics[row].kind() == ExternalScalarKind::none ||
            native_spelling(std::string{
                types.cpp_types.spelling(types.registered.cpp_type[row])}) != normalized) {
            continue;
        }
        if (result && *result != types.registered.semantics[row]) {
            throw std::invalid_argument{
                std::format("Conflicting scalar descriptions for C++ type '{}'", spelling)};
        }
        result = types.registered.semantics[row];
    }
    return result;
}

} // namespace lispb
