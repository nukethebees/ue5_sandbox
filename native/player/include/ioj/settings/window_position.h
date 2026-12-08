#pragma once

namespace ioj {
struct WindowPosition {
    // SDL's automatic desktop placement. Keep the command-line parser independent of SDL.
    static constexpr int automatic{0x1fff0000};

    bool operator==(WindowPosition const&) const = default;

    int x{automatic};
    int y{automatic};
};
}
