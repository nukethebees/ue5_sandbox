#pragma once

#include <Containers/UnrealString.h>

#include <filesystem>

namespace ioj {
inline auto to_unreal_path(std::filesystem::path const& path) -> FString {
    return FString{path.generic_wstring().c_str()};
}
}
