#pragma once

#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/type_registry.h>

#include <type_traits>
#include <vector>

namespace lispb {

class Declarations;

struct Manifest {
    Manifest(int version,
             TypeRegistry registry,
             Declarations& store,
             std::vector<ModuleHandle> ordered_modules);
    Manifest(Manifest const&) = default;
    Manifest(Manifest&&) noexcept(std::is_nothrow_move_constructible_v<decltype(types)>) = default;
    auto operator=(Manifest const& other) -> Manifest&;
    auto operator=(Manifest&& other) noexcept -> Manifest&;

    int schema_version;
    TypeRegistry types;
    Declarations& declarations;
    std::vector<ModuleHandle> modules;
};

} // namespace lispb
