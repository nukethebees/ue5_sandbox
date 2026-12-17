#pragma once

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/registered_types.h>

#include <optional>
#include <string_view>
#include <vector>

namespace lispb {

struct TypeBinding {
    StringId name;
    RegisteredTypeId type;
};

struct TypeRegistry {
    explicit TypeRegistry(RegisteredTypes& storage)
        : cpp_types{storage.cpp_types}
        , declarations{storage.declarations}
        , registered{storage} {}
    TypeRegistry(TypeRegistry const&) = default;
    TypeRegistry(TypeRegistry&&) noexcept = default;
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
    std::vector<TypeBinding> entries;
};

auto external_scalar_schema(Diagnostics& diagnostics,
                            TypeRegistry const& types,
                            std::string_view spelling) -> ErrorOr<std::optional<ExternalScalarId>>;

}
