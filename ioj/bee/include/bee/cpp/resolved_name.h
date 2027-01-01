#pragma once

#include <bee/cpp/symbol_binding.h>

#include <cstddef>

namespace bee::cpp {

struct ResolvedName {
    SymbolBinding symbol;
    // Retain the unresolved suffix of dependent or external member references.
    std::size_t prefix_size{};
};

}
