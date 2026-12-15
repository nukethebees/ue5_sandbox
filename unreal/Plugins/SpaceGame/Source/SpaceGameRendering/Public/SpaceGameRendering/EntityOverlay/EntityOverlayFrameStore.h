#pragma once

#include "ioj/multi_buffer.h"
#include "SpaceGameRendering/EntityOverlay/EntityOverlayTypes.h"

#include "Templates/SharedPointer.h"

class SPACEGAMERENDERING_API FEntityOverlayFrameStore final {
  public:
    static constexpr int32 buffer_count{3};

    [[nodiscard]] auto next() -> FEntityOverlayFrame&;
    void publish();
    [[nodiscard]] auto current() const -> FEntityOverlayFrame const&;
  private:
    ioj::MultiBuffer<FEntityOverlayFrame, buffer_count> frames_;
};

using FEntityOverlayFrameStorePtr = TSharedPtr<FEntityOverlayFrameStore, ESPMode::ThreadSafe>;
using FEntityOverlayFrameStoreConstPtr =
    TSharedPtr<FEntityOverlayFrameStore const, ESPMode::ThreadSafe>;
