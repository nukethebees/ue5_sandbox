#pragma once

#if WITH_EDITORONLY_DATA
#include <Math/MathFwd.h>

class UStaticMeshComponent;

namespace ioj::editor {
SPACEGAME_API void configure_range_preview(UStaticMeshComponent& sphere);

#if WITH_EDITOR
SPACEGAME_API void update_range_preview(UStaticMeshComponent& sphere,
                                        FVector world_centre,
                                        float radius_cm,
                                        FLinearColor team_colour,
                                        float alpha,
                                        bool enabled);
#endif
}
#endif
