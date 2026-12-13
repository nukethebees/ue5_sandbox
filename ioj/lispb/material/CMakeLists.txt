if(IOJ_WITH_UNREAL)
  list(TRANSFORM material_sources PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/../")
  add_library(lispb-material OBJECT)
  target_sources(lispb-material
    PRIVATE
      src/CompiledMaterial.cpp
      ../src/strings.cpp
      ${material_sources}
  )
  target_include_directories(lispb-material
    PUBLIC
      include
      ../include
  )
  target_link_libraries(lispb-material
    PUBLIC
      ioj_defaults
      ioj-core-headers
    PRIVATE
      ioj::unreal_avx2
      ioj::codegen_pch
  )
  ioj_enable_warnings(lispb-material CODEGEN)
  target_link_libraries(ioj PRIVATE lispb-material)

  if(WIN32)
    set_target_properties(lispb-material PROPERTIES
      MSVC_RUNTIME_LIBRARY MultiThreadedDLL
    )
    target_compile_definitions(lispb-material
      PRIVATE
        NDEBUG
    )
    if(IOJ_IS_CLANG_CL)
      target_compile_options(lispb-material
        PRIVATE
          /U_DEBUG
      )
    else()
      target_compile_options(lispb-material
        PRIVATE
          -U_DEBUG
      )
    endif()
  endif()
endif()

add_subdirectory(tests)
