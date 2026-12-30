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

#include <cstdint>
#include <cstdio>
#include <expected>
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

auto local_app_data(FrameArray<char>& output) noexcept -> FilesystemPathResult {
    PWSTR local{};
    auto const status{SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)};
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> directory{local, CoTaskMemFree};
    if (FAILED(status)) {
        return ioj::err<FilesystemPathResult>(
            system_error_message("SHGetKnownFolderPath(LocalAppData)", status));
    }

    auto const size{
        WideCharToMultiByte(CP_UTF8, 0, directory.get(), -1, nullptr, 0, nullptr, nullptr)};
    if (size == 0) {
        return ioj::err<FilesystemPathResult>(
            system_error_message("WideCharToMultiByte(LocalAppData)", GetLastError()));
    }

    output.clear();
    output.resize_uninitialised(static_cast<std::uint32_t>(size));
    if (!WideCharToMultiByte(
            CP_UTF8, 0, directory.get(), -1, output.data(), size, nullptr, nullptr)) {
        return ioj::err<FilesystemPathResult>(
            system_error_message("WideCharToMultiByte(LocalAppData)", GetLastError()));
    }

    return std::string_view{output.data(), output.size() - 1U};
}

}
