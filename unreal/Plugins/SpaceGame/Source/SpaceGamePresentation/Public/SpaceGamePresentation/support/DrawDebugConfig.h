#pragma once

#include <CoreMinimal.h>

#include "DrawDebugConfig.generated.h"

class UWorld;

namespace ioj {
USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FDebugDrawStyle {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Debug")
    FColor colour{FColor::Green};

    UPROPERTY(EditAnywhere, Category = "Debug", meta = (ClampMin = "0"))
    float line_thickness{8.f};

    UPROPERTY(EditAnywhere, Category = "Debug", meta = (ClampMin = "0"))
    float sphere_thickness{8.f};

    UPROPERTY(EditAnywhere, Category = "Debug", meta = (ClampMin = "0"))
    float sphere_radius{100.f};

    UPROPERTY(EditAnywhere, Category = "Debug", meta = (ClampMin = "4"))
    int32 sphere_segments{16};

    UPROPERTY(EditAnywhere, Category = "Debug", meta = (ClampMin = "0"))
    float lifetime{0.f};

    UPROPERTY(EditAnywhere, Category = "Debug")
    uint8 depth_priority{0};

    UPROPERTY(EditAnywhere, Category = "Debug", meta = (ClampMin = "0"))
    float font_scale{1.f};

    UPROPERTY(EditAnywhere, Category = "Debug")
    bool persistent{false};

    UPROPERTY(EditAnywhere, Category = "Debug")
    bool text_draw_shadow{false};
};

struct SPACEGAMEPRESENTATION_API FDrawDebugConfig {
    void draw_line(FVector const& start, FVector const& end) const;
    void draw_sphere(FVector const& start) const;
    void draw_string(FVector const& text_location, FString const& msg) const;

  private:
    auto check_world_valid() const -> bool;

  public:
    TWeakObjectPtr<UWorld> world;
    FDebugDrawStyle style;
};
}
