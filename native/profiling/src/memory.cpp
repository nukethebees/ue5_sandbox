#include "sandbox/profiling/memory.h"

#include <tracy/Tracy.hpp>

#include <atomic>

#ifdef _WIN32
#include <Windows.h>

#include <Psapi.h>

#include <chrono>
#endif

namespace ioj::profiling {
namespace memory_profiling {
constexpr std::int32_t allocation_callstack_depth{16};
std::atomic_bool lightweight_trace{};

auto byte_plot(char const* const name) noexcept -> char const* {
    TracyPlotConfig(name, tracy::PlotFormatType::Memory, true, false, 0);
    return name;
}

auto domain_name(MemoryDomain const domain) noexcept -> char const* {
    switch (domain) {
        case MemoryDomain::PersistentRoot:
            return "Simulation/Persistent Root Memory";
        case MemoryDomain::FrameScratch:
            return "Simulation/Frame Scratch";
        case MemoryDomain::NativeSoa:
            return "Simulation/Native SOA";
        case MemoryDomain::Mimalloc:
            return "Simulation/Mimalloc";
    }

    return "Simulation/Unknown Memory";
}
}

void set_lightweight_trace(bool const enabled) noexcept {
    memory_profiling::lightweight_trace.store(enabled, std::memory_order_relaxed);
}

auto lightweight_trace_enabled() noexcept -> bool {
    return memory_profiling::lightweight_trace.load(std::memory_order_relaxed);
}

#ifdef _WIN32
void record_process_memory() noexcept {
    if (!TracyIsConnected) {
        return;
    }

    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(),
                              reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                              counters.cb)) {
        return;
    }

    static auto const working_set{memory_profiling::byte_plot("Process/Working set")};
    static auto const peak_working_set{memory_profiling::byte_plot("Process/Peak working set")};
    static auto const private_commit{memory_profiling::byte_plot("Process/Private commit")};
    static auto const peak_private_commit{
        memory_profiling::byte_plot("Process/Peak private commit")};
    TracyPlot(working_set, static_cast<std::int64_t>(counters.WorkingSetSize));
    TracyPlot(peak_working_set, static_cast<std::int64_t>(counters.PeakWorkingSetSize));
    TracyPlot(private_commit, static_cast<std::int64_t>(counters.PrivateUsage));
    TracyPlot(peak_private_commit, static_cast<std::int64_t>(counters.PeakPagefileUsage));
}
#endif

void record_memory_allocation(MemoryDomain const domain,
                              void const* const pointer,
                              std::size_t const bytes) noexcept {
    if (pointer != nullptr && !lightweight_trace_enabled()) {
        TracyAllocNS(pointer,
                     bytes,
                     memory_profiling::allocation_callstack_depth,
                     memory_profiling::domain_name(domain));
    }
}

void record_memory_free(MemoryDomain const domain, void const* const pointer) noexcept {
    if (pointer != nullptr && !lightweight_trace_enabled()) {
        TracyFreeN(pointer, memory_profiling::domain_name(domain));
    }
}

void record_tick_memory(std::size_t const game_live_bytes,
                        std::size_t const game_peak_bytes,
                        std::size_t const scratch_requested_bytes,
                        std::uint64_t const total_scratch_block_growths) noexcept {
    static auto const game_live{memory_profiling::byte_plot("Simulation/Game memory live")};
    static auto const game_peak{memory_profiling::byte_plot("Simulation/Game memory peak")};
    static auto const scratch_requested{
        memory_profiling::byte_plot("Simulation/Scratch requested per tick")};
    TracyPlot(game_live, static_cast<std::int64_t>(game_live_bytes));
    TracyPlot(game_peak, static_cast<std::int64_t>(game_peak_bytes));
    TracyPlot(scratch_requested, static_cast<std::int64_t>(scratch_requested_bytes));
    TracyPlot("Simulation/Scratch block growths total",
              static_cast<std::int64_t>(total_scratch_block_growths));

#ifdef _WIN32
    if (!lightweight_trace_enabled()) {
        using Clock = std::chrono::steady_clock;
        static thread_local Clock::time_point next_sample{};
        auto const now{Clock::now()};
        if (now >= next_sample) {
            next_sample = now + std::chrono::milliseconds{250};
            record_process_memory();
        }
    }
#endif
}
}
