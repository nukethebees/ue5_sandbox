#include <lispb/schema/declarations/type_registry.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/external_scalar_kind.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <format>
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

}
