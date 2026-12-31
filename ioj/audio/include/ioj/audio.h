#pragma once

#include <memory>

namespace ioj {
struct AudioSettings;

class Audio {
  public:
    Audio();
    ~Audio();
    Audio(Audio const&) = delete;
    auto operator=(Audio const&) -> Audio& = delete;

    void initialize() noexcept;
    void play_button_pressed(AudioSettings const& settings);

  private:
    struct Playback;
    std::unique_ptr<Playback> playback_;
};
}
