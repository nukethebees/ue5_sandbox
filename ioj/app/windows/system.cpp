#include "app/windows/system.h"

#include "app/cli.h"
#include "app/engine.h"
#include <ioj/expected.h>
#include <ioj/system_error_message.h>

#include <combaseapi.h>
#include <consoleapi.h>
#include <io.h>
#include <knownfolders.h>
#include <shlobj_core.h>
#include <UnrealAgilitySDKLink.inl>

#include <cstdio>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>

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

auto local_app_data() -> FilesystemPathResult {
    PWSTR local{};
    auto const status{SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)};
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> directory{local, CoTaskMemFree};
    if (FAILED(status)) {
        return ioj::err<FilesystemPathResult>(
            system_error_message("SHGetKnownFolderPath(LocalAppData)", status));
    }

    return std::filesystem::path{directory.get()};
}

}
