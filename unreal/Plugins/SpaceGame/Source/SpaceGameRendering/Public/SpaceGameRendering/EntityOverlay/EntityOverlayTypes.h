#pragma once

#include <ioj/ui/entity_overlay.h>
#include <ioj/virtual_array.h>

#include "Containers/Array.h"
#include "Containers/ArrayView.h"
#include "Math/Color.h"
#include "Math/IntPoint.h"
#include "Math/IntRect.h"
#include "Math/Matrix.h"
#include "Math/Vector.h"
#include "Templates/SharedPointer.h"

struct SPACEGAMERENDERING_API FEntityOverlayStyle {
    FVector2f bar_size_pixels{64.0f, 8.0f};
    FVector2f screen_offset_pixels{0.0f, -24.0f};
    float minimum_world_radius{100.0f};
    float maximum_world_radius{1000.0f};
    float minimum_bar_scale{0.5f};
    float maximum_bar_scale{2.0f};
    float inset_pixels{1.0f};
    float maximum_inset_height_ratio{0.4f};
    FLinearColor background_color{0.02f, 0.02f, 0.02f, 0.85f};
    FLinearColor fill_color{0.10f, 0.85f, 0.20f, 1.0f};
};

struct SPACEGAMERENDERING_API FEntityOverlayView {
    FVector3f camera_origin{FVector3f::ZeroVector};
    FMatrix44f view_projection{FMatrix44f::Identity};
    FIntRect view_rect{};
    FIntPoint output_size{};

    [[nodiscard]] auto is_valid() const noexcept -> bool {
        return output_size.X > 0 && output_size.Y > 0 && view_rect.Width() > 0 &&
               view_rect.Height() > 0;
    }
};

struct SPACEGAMERENDERING_API FEntityOverlayFrame {
    ioj::VirtualArray<ioj::ui::entity_overlay::Instance> instances;
};
