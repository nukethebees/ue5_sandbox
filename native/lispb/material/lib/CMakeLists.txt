if(IOJ_WITH_UNREAL)

  add_library(sandbox-material-gen STATIC)
  target_sources(sandbox-material-gen
    PRIVATE
      src/CompiledMaterial.cpp
      src/MaterialIR.cpp
      src/CustomInputs.cpp
      src/Nodes.cpp
      src/Parameters.cpp
      src/NamedNodes.cpp
      src/ValueType.cpp
      src/SourceHash.cpp
  )
  target_include_directories(sandbox-material-gen
    PUBLIC
      include
      ../../include
  )
  target_link_libraries(sandbox-material-gen
    PUBLIC
      sandbox::native_defaults
      native-core-headers
    PRIVATE
      lispb-strings
      ioj::unreal_avx2
      ioj::codegen_pch
  )
  ioj_enable_warnings(sandbox-material-gen CODEGEN)
  ioj_unreal_output(MaterialGen sandbox-material-gen)
  set_target_properties(sandbox-material-gen PROPERTIES OUTPUT_NAME sandbox_material_gen)

  if(WIN32)
    set_target_properties(sandbox-material-gen PROPERTIES
      MSVC_RUNTIME_LIBRARY MultiThreadedDLL
    )
    target_compile_definitions(sandbox-material-gen
      PRIVATE
        NDEBUG _ITERATOR_DEBUG_LEVEL=0
    )
    if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
      target_compile_options(sandbox-material-gen
        PRIVATE
          /U_DEBUG
      )
    else()
      target_compile_options(sandbox-material-gen
        PRIVATE
          -U_DEBUG
      )
    endif()
  endif()
endif()
