#pragma once

#include <ioj/diagnostics.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/level_init.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/try_numeric_cast.h>

#include <cstdint>
#include <utility>

namespace ioj::host {
inline auto append_message_payload(auto& payloads, auto&&... values) -> std::uint16_t {
    auto const index{try_numeric_cast<std::uint16_t>(payloads.size())};
    if (!index) {
        fatal_error("Cannot enqueue message: payload column exceeds the 16-bit index range");
    }

    payloads.emplace_back(std::forward<decltype(values)>(values)...);
    return *index;
}

struct LevelInitialization {
    presentation::LevelInit level;
    presentation::LevelFrame frame;
};
struct LevelPresentation {
    double seconds;
    presentation::LevelFrame frame;
};
enum class ViewportOperation : std::uint8_t { Show, Resize };
struct ViewportUpdate {
    ViewportOperation operation;
    int x;
    int y;
    ScreenResolution size;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct ViewportResult {
    bool synchronized;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
enum class IojToUnrealMessageKind : std::uint8_t {
    InitializeLevel,
    Frame,
    Finish,
    ApplySettings,
    OpenLevel,
    Viewport
};
struct IojToUnrealMessageHandle {
    IojToUnrealMessageKind kind;
    std::uint16_t index;
};
enum class UnrealToIojMessageKind : std::uint8_t {
    ViewportApplied,
    LevelInitialized,
    LevelWorldReady,
    LevelWorldReleased,
    ExitRequested,
    CriticalError
};
struct UnrealToIojMessageHandle {
    UnrealToIojMessageKind kind;
    std::uint16_t index;
};
}
