#include <ioj/require.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

namespace ioj {
struct Utf8StartupCheck {
    Utf8StartupCheck() noexcept {
        require(GetACP() == CP_UTF8,
                "IOJ requires UTF-8 as the active Windows code page. Check the executable manifest "
                "and use Windows 10 version 1903 or later.");
    }
};

static Utf8StartupCheck const utf8_startup_check;
} // namespace ioj
