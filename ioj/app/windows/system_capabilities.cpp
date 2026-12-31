#include <ioj/system_capabilities.h>

#include "app/windows/system.h"
#include <ioj/frame_array.h>

#include <SDL3/SDL_cpuinfo.h>
#include <SDL3/SDL_platform.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <print>
#include <string>

namespace ioj {
namespace {
auto query_windows_platform_capabilities() -> WindowsMemoryCapabilities {
    WindowsMemoryCapabilities capabilities;

    auto const large_page_minimum{GetLargePageMinimum()};
    if (large_page_minimum == 0) {
        capabilities.large_page_access_status = LargePageAccess::Unsupported;
        return capabilities;
    }

    capabilities.large_page_minimum_bytes = static_cast<std::uint64_t>(large_page_minimum);

    HANDLE process_token{nullptr};
    if (!OpenProcessToken(
            GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &process_token)) {
        std::println(stderr,
                     "Could not open the process token while querying large-page access: {}.",
                     GetLastError());
        return capabilities;
    }

    LUID privilege_id{};
    if (!LookupPrivilegeValueW(nullptr, L"SeLockMemoryPrivilege", &privilege_id)) {
        auto const error{GetLastError()};
        CloseHandle(process_token);
        std::println(stderr,
                     "Could not look up the large-page privilege while querying capabilities: {}.",
                     error);
        return capabilities;
    }

    TOKEN_PRIVILEGES privileges{};
    privileges.PrivilegeCount = 1;
    privileges.Privileges[0].Luid = privilege_id;
    privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    SetLastError(ERROR_SUCCESS);
    BOOL const adjusted{AdjustTokenPrivileges(process_token, 0, &privileges, 0, nullptr, nullptr)};
    DWORD const error{GetLastError()};
    CloseHandle(process_token);

    if (adjusted == 0) {
        std::println(stderr,
                     "Could not adjust the process token while querying large-page access: {}.",
                     error);
        return capabilities;
    }

    if (error == ERROR_NOT_ALL_ASSIGNED) {
        capabilities.large_page_access_status = LargePageAccess::PrivilegeUnavailable;
        return capabilities;
    }

    if (error != ERROR_SUCCESS) {
        std::println(stderr, "Unexpected result while enabling large-page access: {}.", error);
        return capabilities;
    }

    capabilities.large_page_access_status = LargePageAccess::Enabled;
    return capabilities;
}
auto windows_version_value(char const* name) -> std::string {
    std::array<char, 768> value{};
    DWORD bytes{sizeof(value)};
    if (RegGetValueA(HKEY_LOCAL_MACHINE,
                     "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                     name,
                     RRF_RT_REG_SZ,
                     nullptr,
                     value.data(),
                     &bytes) != ERROR_SUCCESS) {
        return {};
    }

    return value.data();
}
auto physical_core_count() -> std::uint32_t {
    DWORD bytes{};
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &bytes);
    FrameArray<std::byte> buffer;
    buffer.resize_uninitialised(bytes);
    auto* info{reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data())};
    if (!GetLogicalProcessorInformationEx(RelationProcessorCore, info, &bytes)) {
        return 0;
    }

    std::uint32_t cores{};
    for (DWORD offset{}; offset < bytes; offset += info->Size) {
        info = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + offset);
        ++cores;
    }

    return cores;
}
}
auto query_system_capabilities() -> SystemCapabilities {
    SystemCapabilities result;
    result.platform_name = SDL_GetPlatform();
    SYSTEM_INFO system{};
    GetNativeSystemInfo(&system);
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union"
#pragma clang diagnostic ignored "-Wioj-union-access"
#endif
    switch (system.wProcessorArchitecture) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        case PROCESSOR_ARCHITECTURE_AMD64:
            result.host_architecture = "x86_64";
            break;
        case PROCESSOR_ARCHITECTURE_ARM64:
            result.host_architecture = "ARM64";
            break;
        default:
            result.host_architecture = "Unknown";
            break;
    }

    result.operating_system_version = windows_version_value("ProductName");
    result.operating_system_subversion = std::format("{} (build {})",
                                                     windows_version_value("DisplayVersion"),
                                                     windows_version_value("CurrentBuildNumber"));
    result.logical_core_count = static_cast<std::uint32_t>(SDL_GetNumLogicalCPUCores());
    result.physical_core_count = physical_core_count();
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) {
        result.total_physical_memory_bytes = memory.ullTotalPhys;
    }

    DISPLAY_DEVICEA adapter{};
    adapter.cb = sizeof(adapter);
    for (DWORD index{}; EnumDisplayDevicesA(nullptr, index, &adapter, 0); ++index) {
        if ((adapter.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0) {
            result.primary_gpu_brand = adapter.DeviceString;
            break;
        }
    }

    result.windows = query_windows_platform_capabilities();
    return result;
}
}
