find_package(Vulkan 1.4 REQUIRED)

target_link_libraries(ioj-game
  PRIVATE
    Vulkan::Vulkan
)

target_sources(ioj-game
  PRIVATE
    "renderer.cpp"
)