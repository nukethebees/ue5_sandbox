#include "player/windows/system.h"

#include "player/cli.h"
#include "player/engine.h"
#include <ioj/expected.h>
#include <ioj/system_error_message.h>

#include <combaseapi.h>
#include <consoleapi.h>
#include <fcntl.h>
#include <io.h>
#include <knownfolders.h>
#include <shlobj_core.h>
#include <UnrealAgilitySDKLink.inl>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>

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

auto open_benchmark_output(bool redirect_engine_output)
    -> std::expected<CliOutputFile, std::string> {
    // The GUI subsystem can inherit a valid Win32 output handle even when its CRT stream is
    // unbound.
    auto const process{GetCurrentProcess()};
    HANDLE output{};
    if (!DuplicateHandle(process,
                         GetStdHandle(STD_OUTPUT_HANDLE),
                         process,
                         &output,
                         0,
                         FALSE,
                         DUPLICATE_SAME_ACCESS)) {
        return std::unexpected{system_error_message("DuplicateHandle(stdout)", GetLastError())};
    }

    auto const descriptor{
        _open_osfhandle(reinterpret_cast<std::intptr_t>(output), _O_WRONLY | _O_BINARY)};
    if (descriptor < 0) {
        auto const error{std::error_code{errno, std::generic_category()}.message()};
        CloseHandle(output);
        return std::unexpected{"Opening benchmark stdout: " + error};
    }
    CliOutputFile result{_fdopen(descriptor, "wb"), &std::fclose};
    if (!result) {
        auto const error{std::error_code{errno, std::generic_category()}.message()};
        _close(descriptor);
        return std::unexpected{"Opening benchmark result stream: " + error};
    }

    if (redirect_engine_output) {
        // Unreal's feedback context uses CRT stdout. Its Windows console device uses the process
        // handle.
        if (_fileno(stderr) >= 0 && _fileno(stdout) >= 0) {
            if (_dup2(_fileno(stderr), _fileno(stdout)) != 0) {
                return std::unexpected{"Redirecting engine stdout: " +
                                       std::error_code{errno, std::generic_category()}.message()};
            }
        } else {
            std::FILE* sink{};
            if (freopen_s(&sink, "NUL", "w", stdout) != 0) {
                return std::unexpected{"Opening engine log sink: " +
                                       std::error_code{errno, std::generic_category()}.message()};
            }
        }
        auto const engine_output{reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stdout)))};
        if (!SetStdHandle(STD_OUTPUT_HANDLE, engine_output)) {
            return std::unexpected{
                system_error_message("SetStdHandle(engine stdout)", GetLastError())};
        }
    }
    return result;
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
