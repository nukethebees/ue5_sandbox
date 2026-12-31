#include <ioj/audio.h>

#include <ioj/paths.h>
#include <ioj/profiling/scope.h>
#include <ioj/require.h>
#include <ioj/settings/audio_settings.h>

#include <miniaudio.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <memory>
#include <new>
#include <utility>

namespace ioj {
struct Audio::Playback {
    ma_engine engine;
    ma_sound button;
};

Audio::Audio() = default;
Audio::~Audio() {
    if (playback_) {
        ma_sound_uninit(&playback_->button);
        ma_engine_uninit(&playback_->engine);
    }
}

void Audio::initialize() noexcept {
    IOJ_PROFILE_SCOPE("Audio::initialize");
    if (playback_) {
        return;
    }

    auto const* root{SDL_getenv("IOJ_ROOT")};
    require(root && *root, "IOJ_ROOT is unset");

    FrameArray<char> buffer;
    auto const path{paths::join(
        root, "audio/sci-fi_ds_2220mb/SCICmpt_Computer Beep High 01_B00M_SFDS.wav", buffer)};
    std::unique_ptr<Playback> playback{new (std::nothrow) Playback{}};
    require(playback != nullptr, "Failed to allocate audio playback");

    auto& engine{playback->engine};
    require(ma_engine_init(nullptr, &engine) == MA_SUCCESS, "Failed to initialize audio engine");
    require(ma_device_get_context(ma_engine_get_device(&engine))->backend != ma_backend_null,
            "No audio playback device available");

    auto config{ma_sound_config_init_2(&engine)};
    config.pFilePath = path.data();
    config.flags = MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION;
    config.rangeEndInPCMFrames = ma_engine_get_sample_rate(&engine) / 2;
    require(ma_sound_init_ex(&engine, &config, &playback->button) == MA_SUCCESS,
            "Failed to load button sound");

    playback_ = std::move(playback);
}

void Audio::play_button_pressed(AudioSettings const& settings) {
    if (!playback_) {
        return;
    }

    auto& button{playback_->button};
    auto const master{std::clamp(settings.master_volume, 0.f, 1.f)};
    auto const ui{std::clamp(settings.ui_volume, 0.f, 1.f)};
    ma_sound_stop(&button);
    ma_sound_seek_to_pcm_frame(&button, 0);
    ma_sound_set_volume(&button, master * ui);
    ma_sound_start(&button);
}
}
