#pragma once

#include <memory_resource>

namespace sbx::memory {

#ifdef IOJ_MIMALLOC_EXPORTS
#define IOJ_MIMALLOC_API __declspec(dllexport)
#else
#define IOJ_MIMALLOC_API __declspec(dllimport)
#endif

[[nodiscard]] IOJ_MIMALLOC_API auto mimalloc_resource() noexcept -> std::pmr::memory_resource*;

#undef IOJ_MIMALLOC_API

}
