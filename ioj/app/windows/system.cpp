#include "app/windows/system.h"

#include "app/cli.h"

#include <consoleapi.h>
#include <io.h>

#include <cstdio>

namespace ioj {
void attach_parent_console() {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        std::FILE* console{};
        if (_fileno(stdout) < 0) {
            freopen_s(&console, "CONOUT$", "w", stdout);
        }
        if (_fileno(stderr) < 0) {
            freopen_s(&console, "CONOUT$", "w", stderr);
        }
    }
}
}
