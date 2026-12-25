add_executable(ioj-core-benchmarks)
ioj_stage_runtime_dependencies(ioj-core-benchmarks)
target_sources(ioj-core-benchmarks
  PRIVATE
    projectile_intercept_benchmarks.cpp
    virtual_array_benchmarks.cpp
)
target_link_libraries(ioj-core-benchmarks
  PRIVATE
    ioj
    benchmark::benchmark_main
)
ioj_enable_warnings(ioj-core-benchmarks)

if(IOJ_IS_CLANG_CL AND NOT IOJ_WITH_UNREAL)
  function(ioj_add_virtual_array_benchmark target)
    add_executable(${target} EXCLUDE_FROM_ALL)
    set_target_properties(${target} PROPERTIES UNITY_BUILD OFF)
    ioj_stage_runtime_dependencies(${target})
    target_sources(${target}
      PRIVATE
        virtual_array_benchmarks.cpp
    )
    target_link_libraries(${target}
      PRIVATE
        ioj
        benchmark::benchmark_main
    )
    ioj_enable_warnings(${target})
  endfunction()

  ioj_add_virtual_array_benchmark(ioj-virtual-array-eh-on)
  ioj_add_virtual_array_benchmark(ioj-virtual-array-eh-off)
  target_compile_options(ioj-virtual-array-eh-off
    PRIVATE
      /EHs-c-
  )
endif()
