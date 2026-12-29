#pragma once

#include <ioj/settings/geometry_shapes.h>

#include <Containers/UnrealString.h>

#include <expected>
#include <vector>

class UStaticMesh;

namespace ioj::editor {
SANDBOXEDITOR_API auto extract_launch_points(UStaticMesh const& mesh, FString const& pattern)
    -> std::expected<std::vector<settings::FighterLaunchPoint>, FString>;
SANDBOXEDITOR_API auto export_entity_geometry(FString const& path) -> std::expected<void, FString>;
}
