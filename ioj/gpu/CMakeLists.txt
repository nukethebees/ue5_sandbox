find_package(Vulkan 1.4 REQUIRED)

set(gpu_debug_in false)
if(IOJ_DEBUG_GPU)
  set(gpu_debug_in true)
endif()

configure_file(
  gpu_config.h.in
  "${CMAKE_CURRENT_BINARY_DIR}/include/ioj/gpu_config.h"
  @ONLY
)

target_link_libraries(ioj
  PRIVATE
    Vulkan::Vulkan
)

target_sources(ioj
  PRIVATE
    gpu_device.cpp
    gpu_instance.cpp
    vulkan.cpp
)

target_include_directories(ioj
  PRIVATE
    "include"
    "${CMAKE_CURRENT_BINARY_DIR}/include"
)
