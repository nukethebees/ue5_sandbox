#include "SandboxCore/TraceScope.h"

#include <HAL/PlatformProcess.h>
#include <Windows/WindowsHWrapper.h>

// The benchmark host loads Tracy before Unreal. The stock Shipping player uses the same game DLL.
#pragma push_macro("TRACY_ENABLE")
#pragma push_macro("TRACY_ON_DEMAND")
#pragma push_macro("TRACY_MANUAL_LIFETIME")
#ifndef TRACY_ENABLE
#define TRACY_ENABLE
#define TRACY_ON_DEMAND
#define TRACY_MANUAL_LIFETIME
#endif
#include <tracy/TracyC.h>
#pragma pop_macro("TRACY_MANUAL_LIFETIME")
#pragma pop_macro("TRACY_ON_DEMAND")
#pragma pop_macro("TRACY_ENABLE")

namespace {
struct FTracyFunctions {
    decltype(&___tracy_emit_zone_begin) begin{};
    decltype(&___tracy_emit_zone_end) end{};
    decltype(&___tracy_profiler_started) started{};
};

auto const& tracy_functions() {
    static FTracyFunctions const functions{[] {
        FTracyFunctions api;
        if (auto const dll{GetModuleHandleW(L"SandboxTracyClient.dll")}) {
            api.begin = reinterpret_cast<decltype(api.begin)>(
                FPlatformProcess::GetDllExport(dll, TEXT("___tracy_emit_zone_begin")));
            api.end = reinterpret_cast<decltype(api.end)>(
                FPlatformProcess::GetDllExport(dll, TEXT("___tracy_emit_zone_end")));
            api.started = reinterpret_cast<decltype(api.started)>(
                FPlatformProcess::GetDllExport(dll, TEXT("___tracy_profiler_started")));
        }
        return api;
    }()};
    return functions;
}
}

FSandboxTraceSite::FSandboxTraceSite(char const* name,
                                     char const* function,
                                     char const* file,
                                     uint32 line) {
    auto const& api{tracy_functions()};
    if (api.begin && api.end && api.started) {
        location_ = new ___tracy_source_location_data{name, function, file, line, 0};
    }
}
FSandboxTraceSite::~FSandboxTraceSite() {
    delete location_;
}

FSandboxTraceScope::FSandboxTraceScope(FSandboxTraceSite const& site) {
    if (site.location_ && tracy_functions().started()) {
        auto const zone{tracy_functions().begin(site.location_, 1)};
        if (zone.active) {
            active_ = true;
            connection_ = zone.connectionId;
            id_ = zone.id;
        }
    }
}
FSandboxTraceScope::~FSandboxTraceScope() {
    if (active_) {
        tracy_functions().end({id_, 1, connection_});
    }
}
