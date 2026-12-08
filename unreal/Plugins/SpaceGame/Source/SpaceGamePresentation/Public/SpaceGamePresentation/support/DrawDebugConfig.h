#pragma once

#include <ioj/settings/presentation_styles.h>

#include <CoreMinimal.h>

class UWorld;

namespace ioj {
struct SPACEGAMEPRESENTATION_API FDrawDebugConfig {
    void draw_line(FVector const& start, FVector const& end) const;
    void draw_sphere(FVector const& start) const;
    void draw_string(FVector const& text_location, FString const& msg) const;

    TWeakObjectPtr<UWorld> world;
    settings::DebugDraw style;
  private:
    auto check_world_valid() const -> bool;
};
}
