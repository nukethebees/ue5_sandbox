#pragma once

#include <ioj/vulkan_fwd.h>

namespace ioj {
class GpuInstance {
  public:
    GpuInstance() noexcept;

    ~GpuInstance();

    GpuInstance(GpuInstance const&) = delete;
    GpuInstance(GpuInstance&& other) noexcept;

    auto operator=(GpuInstance const&) -> GpuInstance& = delete;
    auto operator=(GpuInstance&& other) noexcept -> GpuInstance&;

    auto handle() const noexcept -> VkInstance { return instance_; }

  private:
    VkInstance instance_{};
};
}
