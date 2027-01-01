#pragma once

#include <ioj/vulkan_fwd.h>

#include <cstdint>
#include <optional>

namespace ioj {
class GpuDevice {
  public:
    GpuDevice() noexcept = default;
    ~GpuDevice();

    GpuDevice(GpuDevice const&) = delete;
    GpuDevice(GpuDevice&& other) noexcept;

    auto operator=(GpuDevice const&) -> GpuDevice& = delete;
    auto operator=(GpuDevice&& other) noexcept -> GpuDevice&;

    void create(VkPhysicalDevice physical_device,
                std::uint32_t queue_family_index,
                VkSurfaceKHR surface) noexcept;

    auto handle() const noexcept -> VkDevice { return device_; }
    auto queue() const noexcept -> VkQueue { return queue_; }

  private:
    VkDevice device_{};
    VkQueue queue_{};
};

auto select_physical_device(VkInstance instance) noexcept -> VkPhysicalDevice;
auto find_queue_family(VkPhysicalDevice device, VkSurfaceKHR surface) noexcept
    -> std::optional<std::uint32_t>;
}
