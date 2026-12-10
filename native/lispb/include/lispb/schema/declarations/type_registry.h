#pragma once

#include <lispb/indices.h>
#include <lispb/schema/declarations/registered_types.h>

#include <map>
#include <optional>
#include <string_view>
#include <type_traits>

namespace lispb {

struct TypeRegistry {
    explicit TypeRegistry(RegisteredTypes& storage)
        : cpp_types{storage.cpp_types}
        , declarations{storage.declarations}
        , registered{storage} {}
    TypeRegistry(TypeRegistry const&) = default;
    TypeRegistry(TypeRegistry&&) noexcept(std::is_nothrow_move_constructible_v<decltype(entries)>) =
        default;
    // Document transactions copy bindings while retaining shared immutable metadata versions.
    auto operator=(TypeRegistry const& other) -> TypeRegistry&;
    auto operator=(TypeRegistry&& other) noexcept -> TypeRegistry&;

    auto find(std::string_view name) const -> std::optional<RegisteredTypeId>;
    auto find(StringId name) const -> std::optional<RegisteredTypeId>;
    auto bind(StringId name, RegisteredTypeId type) -> bool;
    auto add(std::string_view name, cpp::CppTypeId type, ExternalScalarId scalar = {}) -> bool;
    auto add(StringId name, cpp::CppTypeId type, ExternalScalarId scalar = {}) -> bool;
    void clear();

    cpp::CppTypes& cpp_types;
    Declarations& declarations;
    RegisteredTypes& registered;
    std::map<StringId, RegisteredTypeId> entries;
};

auto external_scalar_schema(TypeRegistry const& types, std::string_view spelling)
    -> std::optional<ExternalScalarId>;

}
