#include <ioj/audio.h>

#include <ioj/files.h>
#include <ioj/profiling/scope.h>
#include <ioj/settings/audio_settings.h>

#include <miniaudio.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <print>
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

void Audio::initialize() {
    IOJ_PROFILE_SCOPE("Audio::initialize");
    if (playback_) {
        return;
    }

    auto const* root{SDL_getenv("IOJ_ROOT")};
    if (!root || !*root) {
        std::println(stderr, "Audio disabled: IOJ_ROOT is unset.");
        return;
    }

    auto const path{std::filesystem::path{reinterpret_cast<char8_t const*>(root)} / "audio" /
                    "sci-fi_ds_2220mb" / "SCICmpt_Computer Beep High 01_B00M_SFDS.wav"};
    auto playback{std::make_unique<Playback>()};
    auto& engine{playback->engine};
    if (auto const result{ma_engine_init(nullptr, &engine)}; result != MA_SUCCESS) {
        std::println(stderr, "Audio disabled: {}", ma_result_description(result));
        return;
    }

    if (ma_device_get_context(ma_engine_get_device(&engine))->backend == ma_backend_null) {
        ma_engine_uninit(&engine);
        std::println(stderr, "Audio disabled: no playback device available.");
        return;
    }

    auto config{ma_sound_config_init_2(&engine)};
    config.pFilePathW = path.c_str();
    config.flags = MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION;
    config.rangeEndInPCMFrames = ma_engine_get_sample_rate(&engine) / 2;
    if (auto const result{ma_sound_init_ex(&engine, &config, &playback->button)};
        result != MA_SUCCESS) {
        ma_engine_uninit(&engine);
        std::println(stderr,
                     "Audio disabled: cannot load {}: {}",
                     path_to_utf8(path),
                     ma_result_description(result));
        return;
    }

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
