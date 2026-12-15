#pragma once

#include "SpaceGameRendering/EntityOverlay/EntityOverlayFrameStore.h"

#include "Misc/Optional.h"

class FTextureRenderTargetResource;

class SPACEGAMERENDERING_API FEntityOverlayRenderer {
  public:
    void render(FEntityOverlayFrameStoreConstPtr frame_store,
                FEntityOverlayView const& view,
                FEntityOverlayStyle const& style,
                FTextureRenderTargetResource* output_resource) const;
};
