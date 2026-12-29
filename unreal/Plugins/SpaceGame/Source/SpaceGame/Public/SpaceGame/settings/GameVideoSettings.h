#pragma once

#include <ioj/settings/video_settings.h>

namespace ioj {

class USpaceGameUserSettings;

class SPACEGAME_API FGameVideoSettings {
  public:
    void apply_quality(VideoSettings const& state) const;

  private:
    void write_non_display(USpaceGameUserSettings& settings, VideoSettings const& state) const;
};

} // namespace ioj
