#pragma once

#include <ioj/input/physical/keyboard_layout.h>
#include <ioj/system_capabilities.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>

namespace ioj::host {
struct KeyboardLayoutView {
    std::array<std::string_view, std::tuple_size_v<decltype(KeyboardLayout::names)>> names;
};
struct SystemCapabilitiesView {
    auto copy() const -> SystemCapabilities {
        return {
            .platform_name = std::string{platform_name},
            .host_architecture = std::string{host_architecture},
            .operating_system_version = std::string{operating_system_version},
            .operating_system_subversion = std::string{operating_system_subversion},
            .cpu_vendor = std::string{cpu_vendor},
            .cpu_brand = std::string{cpu_brand},
            .primary_gpu_brand = std::string{primary_gpu_brand},
            .physical_core_count = physical_core_count,
            .logical_core_count = logical_core_count,
            .total_physical_memory_bytes = total_physical_memory_bytes,
            .cpu_simd = cpu_simd,
            .windows = windows,
        };
    }

    std::string_view platform_name;
    std::string_view host_architecture;
    std::string_view operating_system_version;
    std::string_view operating_system_subversion;
    std::string_view cpu_vendor;
    std::string_view cpu_brand;
    std::string_view primary_gpu_brand;
    std::uint32_t physical_core_count;
    std::uint32_t logical_core_count;
    std::uint64_t total_physical_memory_bytes;
    CpuSimdCapabilities cpu_simd;
    WindowsMemoryCapabilities windows;
};
}
