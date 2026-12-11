#pragma once

#include "CoreTypes.h"

struct ___tracy_source_location_data;

class SANDBOXCORE_API FSandboxTraceSite {
  public:
    FSandboxTraceSite(char const* name, char const* function, char const* file, uint32 line);
    ~FSandboxTraceSite();
    FSandboxTraceSite(FSandboxTraceSite const&) = delete;
    bool available() const { return location_ != nullptr; }

  private:
    friend class FSandboxTraceScope;
    ___tracy_source_location_data const* location_{};
};

class SANDBOXCORE_API FSandboxTraceScope {
  public:
    explicit FSandboxTraceScope(FSandboxTraceSite const& site);
    ~FSandboxTraceScope();
    FSandboxTraceScope(FSandboxTraceScope const&) = delete;

  private:
    uint64 connection_{};
    uint32 id_{};
    bool active_{};
};

#define SANDBOX_TRACE_SCOPE(label)                                                         \
    static FSandboxTraceSite const UE_JOIN(trace_site_,                                    \
                                           __LINE__){label, __func__, __FILE__, __LINE__}; \
    FSandboxTraceScope const UE_JOIN(trace_scope_, __LINE__) {                             \
        UE_JOIN(trace_site_, __LINE__)                                                     \
    }
