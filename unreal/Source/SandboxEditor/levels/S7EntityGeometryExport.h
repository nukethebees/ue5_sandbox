#pragma once

#include "SandboxEditor/levels/S7AuthoringResult.h"
#include <ioj/settings/geometry_shapes.h>

#include <CoreMinimal.h>

#include <vector>

class UStaticMesh;

namespace ioj::editor {
SANDBOXEDITOR_API auto extract_launch_points(UStaticMesh const& mesh, FString const& pattern)
    -> S7AuthoringResult<std::vector<settings::FighterLaunchPoint>>;
SANDBOXEDITOR_API auto export_entity_geometry(FString const& path) -> S7AuthoringResult<void>;
SANDBOXEDITOR_API auto entity_geometry_path() -> FString;
}
