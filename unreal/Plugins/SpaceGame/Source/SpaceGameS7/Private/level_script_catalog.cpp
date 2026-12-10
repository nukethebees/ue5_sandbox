#include <SpaceGameS7/level_script_catalog.h>

#include <ioj/paths.h>

#include <SandboxCore/editor_paths.h>
#include <SandboxCore/PathConversion.h>

#include <Misc/Paths.h>

namespace ioj::levels::authoring {
auto default_level_script_directory() -> FString {
#if WITH_EDITOR
    return editor::level_scripts_directory();
#else
    return FPaths::ConvertRelativePathToFull(
        to_unreal_path(paths::level_scripts(*FPaths::ProjectDir())));
#endif
}

} // namespace ioj::levels::authoring
