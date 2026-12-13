#pragma once

#include <array>
#include <filesystem>
#include <vector>

namespace ioj::presentation {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct AudioSourceRoot {
    std::filesystem::path path;
    bool valid{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct AudioSource {
    std::filesystem::path relative_path;
    std::filesystem::path path;
    bool valid{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

struct AudioLibraryResolution {
    AudioSourceRoot root;
    std::vector<AudioSource> directories;
    AudioSource menu_ambience_source;
    AudioSource menu_button_pressed_source;
    AudioSource player_ship_ambience_source;
    AudioSource player_laser_source;
    std::array<AudioSource, 6> death_impact_sources;
};

auto resolve_audio_source_library(std::filesystem::path const& configured_root)
    -> AudioLibraryResolution;
}
