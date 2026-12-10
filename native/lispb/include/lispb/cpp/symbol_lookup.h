#pragma once
#include <lispb/cpp/lookup_status.h>
#include <lispb/cpp/symbol_binding.h>

namespace lispb::cpp {
struct SymbolLookup {
    LookupStatus status{LookupStatus::missing};
    SymbolBinding symbol;
};
}
