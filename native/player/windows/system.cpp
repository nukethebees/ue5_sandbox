#include "player/windows/system.h"

#include "player/cli.h"
#include "player/engine.h"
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
void prepare_cli_stdout() {
    if (_fileno(stdout) >= 0) {
        return;
    }

    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        std::FILE* console{};
        freopen_s(&console, "CONOUT$", "w", stdout);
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
