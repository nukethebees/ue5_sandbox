#pragma once

#include <Containers/UnrealString.h>
#include <Misc/Paths.h>

#if WITH_EDITOR
namespace ioj::editor {
inline auto repository_directory() -> FString {
    return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../"));
}

inline auto level_scripts_directory() -> FString {
    return repository_directory() / TEXT("LevelScripts");
}
}
#endif
