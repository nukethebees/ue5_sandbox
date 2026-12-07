#pragma once

#include "SandboxEditor/levels/S7AuthoringResult.h"

#include <CoreMinimal.h>

namespace ioj {
class USpaceGameLevelConfig;
}

namespace ioj::editor {
auto check_entity_collision_meshes(USpaceGameLevelConfig const& config) -> FString;
void warn_about_missing_entity_sockets(USpaceGameLevelConfig const& config);
SANDBOXEDITOR_API auto export_entity_geometry(FString const& path) -> S7AuthoringResult<void>;
SANDBOXEDITOR_API auto entity_geometry_path() -> FString;
}
