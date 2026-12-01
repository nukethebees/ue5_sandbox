#include "format_generated.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#endif

namespace lispb::codegen::detail {
namespace {

class FormatTemporary {
  public:
    explicit FormatTemporary(std::filesystem::path const& destination)
        : filename_{destination.filename()} {
        static std::atomic<unsigned> sequence{};
        auto const root{std::filesystem::temp_directory_path()};
        auto const stamp{std::chrono::steady_clock::now().time_since_epoch().count()};
        do {
            directory_ = root / std::format("lispb-format-{}-{}", stamp, sequence++);
        } while (!std::filesystem::create_directory(directory_));
    }
    ~FormatTemporary() {
        std::error_code ignored;
        std::filesystem::remove(path(), ignored);
        std::filesystem::remove(directory_, ignored);
    }
    FormatTemporary(FormatTemporary const&) = delete;
    auto operator=(FormatTemporary const&) -> FormatTemporary& = delete;
    auto path() const -> std::filesystem::path { return directory_ / filename_; }
  private:
    std::filesystem::path directory_;
    std::filesystem::path filename_;
};

auto style_path(std::filesystem::path const& destination) -> std::filesystem::path {
    auto directory{std::filesystem::absolute(destination).parent_path()};
    while (!directory.empty()) {
        auto const candidate{directory / ".clang-format"};
        if (std::filesystem::is_regular_file(candidate)) {
            return candidate;
        }
        auto const parent{directory.parent_path()};
        if (parent == directory) {
            break;
        }
        directory = parent;
    }
    throw std::runtime_error{
        std::format("No .clang-format found for generated file: {}", destination.string())};
}

auto normalize_line_endings(std::string const& content) -> std::string {
    std::string result;
    result.reserve(content.size());
    for (std::size_t index{}; index < content.size(); ++index) {
        if (content[index] == '\r') {
            if (index + 1 < content.size() && content[index + 1] == '\n') {
                ++index;
            }
            result.push_back('\n');
        } else {
            result.push_back(content[index]);
        }
    }
    return result;
}

#if defined(_WIN32)
auto quote_argument(std::wstring const& argument) -> std::wstring {
    std::wstring result{L"\""};
    std::size_t backslashes{};
    for (wchar_t const character : argument) {
        if (character == L'\\') {
            ++backslashes;
            continue;
        }
        result.append(character == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
        result += character;
        backslashes = 0;
    }
    result.append(backslashes * 2, L'\\');
    result += L'"';
    return result;
}
#endif

void run_formatter(std::filesystem::path const& file_list, std::filesystem::path const& style) {
    std::filesystem::path const executable{IOJ_CLANG_FORMAT_EXECUTABLE};
#if defined(_WIN32)
    auto command{std::format(L"{} -i {} {}",
                             quote_argument(executable.wstring()),
                             quote_argument(std::format(L"--style=file:{}", style.wstring())),
                             quote_argument(std::format(L"--files={}", file_list.wstring())))};
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.c_str(),
                        command.data(),
                        nullptr,
                        nullptr,
                        false,
                        CREATE_NO_WINDOW,
                        nullptr,
                        nullptr,
                        &startup,
                        &process)) {
        throw std::runtime_error{
            std::format("Cannot launch clang-format: {}", executable.string())};
    }
    auto const wait_result{WaitForSingleObject(process.hProcess, INFINITE)};
    DWORD exit_code{};
    auto const have_exit_code{GetExitCodeProcess(process.hProcess, &exit_code)};
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (wait_result != WAIT_OBJECT_0 || !have_exit_code || exit_code != 0) {
        throw std::runtime_error{"clang-format failed for generated output"};
    }
#else
    auto const executable_string{executable.string()};
    auto const style_argument{"--style=file:" + style.string()};
    auto const files_argument{"--files=" + file_list.string()};
    auto const child{fork()};
    if (child == -1) {
        throw std::runtime_error{"Cannot launch clang-format"};
    }
    if (child == 0) {
        execl(executable_string.c_str(),
              executable_string.c_str(),
              "-i",
              style_argument.c_str(),
              files_argument.c_str(),
              nullptr);
        _exit(127);
    }
    int status{};
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited == -1 && errno == EINTR);
    if (waited == -1 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        throw std::runtime_error{"clang-format failed for generated output"};
    }
#endif
}

}

auto format_generated(std::span<FormatInput const> files) -> std::vector<std::string> {
    struct FormatBatch {
        std::filesystem::path style;
        std::vector<std::size_t> indices;
    };

    std::vector<std::unique_ptr<FormatTemporary>> temporaries;
    std::vector<FormatBatch> batches;
    auto const file_count{files.size()};
    temporaries.reserve(file_count);
    for (std::size_t index{}; index < file_count; ++index) {
        auto const& file{files[index]};
        auto const style{style_path(file.destination)};
        auto const batch{std::ranges::find(batches, style, &FormatBatch::style)};
        if (batch == batches.end()) {
            batches.push_back({style, {index}});
        } else {
            batch->indices.push_back(index);
        }
        // Preserve the basename so clang-format recognizes the source's matching header.
        auto& temporary{
            temporaries.emplace_back(std::make_unique<FormatTemporary>(file.destination))};
        std::ofstream output{temporary->path(), std::ios::binary};
        auto const content{file.content};
        output.write(content.data(), static_cast<std::streamsize>(content.size()));
        output.close();
        if (!output) {
            throw std::runtime_error{"Cannot write temporary clang-format input"};
        }
    }
    std::ranges::sort(batches, {}, &FormatBatch::style);
    for (auto const& [style, indices] : batches) {
        FormatTemporary file_list{"files.txt"};
        std::ofstream output{file_list.path(), std::ios::binary};
        for (auto const index : indices) {
            auto const path{temporaries[index]->path().generic_u8string()};
            output.write(reinterpret_cast<char const*>(path.data()),
                         static_cast<std::streamsize>(path.size()));
            output.put('\n');
        }
        output.close();
        if (!output) {
            throw std::runtime_error{"Cannot write temporary clang-format file list"};
        }
        run_formatter(file_list.path(), style);
    }
    std::vector<std::string> formatted;
    formatted.reserve(file_count);
    for (auto const& temporary : temporaries) {
        std::ifstream input{temporary->path(), std::ios::binary};
        if (!input) {
            throw std::runtime_error{"Cannot read formatted generated output"};
        }
        auto const content{
            std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}}};
        formatted.push_back(normalize_line_endings(content));
    }
    return formatted;
}

}
