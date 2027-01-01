#pragma once
#include <bee/cpp/lookup_status.h>
#include <bee/cpp/symbol_binding.h>

namespace bee::cpp {
struct SymbolLookup {
    LookupStatus status{LookupStatus::missing};
    SymbolBinding symbol;
};
}
