#pragma once

#include <cstddef>
#include <cstdint>

#if defined(_WIN32) && defined(IOJ_TRACY_MEMORY_EXPORTS)
#define IOJ_TRACY_MEMORY_API __declspec(dllexport)
#else
#define IOJ_TRACY_MEMORY_API
#endif

namespace ioj {
namespace profiling {
enum class MemoryDomain : std::uint8_t {
    PersistentRoot,
    FrameScratch,
    NativeSoa,
    Mimalloc,
};

extern "C" IOJ_TRACY_MEMORY_API void set_lightweight_trace(bool enabled) noexcept;
extern "C" IOJ_TRACY_MEMORY_API auto lightweight_trace_enabled() noexcept -> bool;
#ifdef _WIN32
extern "C" IOJ_TRACY_MEMORY_API void record_process_memory() noexcept;
#endif

extern "C" IOJ_TRACY_MEMORY_API void
    record_memory_allocation(MemoryDomain domain, void const* pointer, std::size_t bytes) noexcept;
extern "C" IOJ_TRACY_MEMORY_API void record_memory_free(MemoryDomain domain,
                                                        void const* pointer) noexcept;
extern "C" IOJ_TRACY_MEMORY_API void
    record_tick_memory(std::size_t game_live_bytes,
                       std::size_t game_peak_bytes,
                       std::size_t scratch_requested_bytes,
                       std::uint64_t total_scratch_block_growths) noexcept;
}
}

#undef IOJ_TRACY_MEMORY_API
