find_package(Vulkan 1.4 REQUIRED)

target_link_libraries(ioj
  PRIVATE
    Vulkan::Vulkan
)

target_sources(ioj
  PRIVATE
    gpu_device.cpp
    gpu_instance.cpp
    renderer.cpp
)

target_include_directories(ioj
  PRIVATE
    "include"
)
