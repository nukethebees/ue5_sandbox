#include <SpaceGameS7/level_script_catalog.h>

#include <SandboxCore/editor_paths.h>

#include <Misc/Paths.h>

namespace ioj::levels::authoring {
auto default_level_script_directory() -> FString {
#if WITH_EDITOR
    return editor::level_scripts_directory();
#else
    return FPaths::ConvertRelativePathToFull(
        FPaths::Combine(FPaths::ProjectDir(), TEXT("LevelScripts")));
#endif
}

} // namespace ioj::levels::authoring
