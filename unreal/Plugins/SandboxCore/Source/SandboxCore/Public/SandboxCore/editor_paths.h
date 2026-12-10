#pragma once

#include <ioj/paths.h>

#include <SandboxCore/PathConversion.h>

#include <Containers/UnrealString.h>
#include <Misc/Paths.h>

#if WITH_EDITOR
namespace ioj::editor {
inline auto repository_directory() -> FString {
    return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../"));
}

inline auto level_scripts_directory() -> FString {
    return to_unreal_path(paths::level_scripts(*repository_directory()));
}
}
#endif
