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
    if (_fileno(stdout) >= 0 && _fileno(stderr) >= 0) {
        return;
    }

    // Attaching can replace a pipe or file supplied by the calling process.
    auto const output{GetStdHandle(STD_OUTPUT_HANDLE)};
    auto const error{GetStdHandle(STD_ERROR_HANDLE)};
    if ((output && output != INVALID_HANDLE_VALUE) || (error && error != INVALID_HANDLE_VALUE)) {
        return;
    }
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
