#pragma once

#include <ioj/vulkan_fwd.h>

#include <span>

namespace ioj {
class GpuInstance {
  public:
    using ExtensionsView = std::span<char const* const>;

    GpuInstance() noexcept = default;
    explicit GpuInstance(ExtensionsView extensions) noexcept;

    ~GpuInstance();

    GpuInstance(GpuInstance const&) = delete;
    GpuInstance(GpuInstance&& other) noexcept;

    auto operator=(GpuInstance const&) -> GpuInstance& = delete;
    auto operator=(GpuInstance&& other) noexcept -> GpuInstance&;

    auto handle() const noexcept -> VkInstance { return instance_; }

  private:
    VkInstance instance_{nullptr};
};
}
