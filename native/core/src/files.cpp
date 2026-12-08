#include <ioj/files.h>

#include <ioj/expected.h>

#include <array>
#include <cerrno>
#include <format>
#include <fstream>
#include <ios>
#include <random>

namespace ioj {
auto read_file(std::filesystem::path const& path) -> FileReadResult {
    errno = 0;
    std::ifstream input{path, std::ios::binary};
    if (!input) {
        return ioj::err<FileReadResult>(
            FileReadErrorCode::OpenFailed, path, std::error_code{errno, std::generic_category()});
    }

    std::string result;
    std::array<char, 8192> buffer;
    while (input.read(buffer.data(), buffer.size())) {
        result.append(buffer.data(), buffer.size());
    }
    result.append(buffer.data(), static_cast<std::size_t>(input.gcount()));
    if (!input.eof() || input.bad()) {
        return ioj::err<FileReadResult>(FileReadErrorCode::ReadFailed,
                                        path,
                                        errno ? std::error_code{errno, std::generic_category()}
                                              : std::make_error_code(std::errc::io_error));
    }

    return result;
}
auto write_text_file_atomically(std::filesystem::path const& path, std::string_view text)
    -> std::expected<void, std::string> {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return std::unexpected{std::format("{}: {}", path_to_utf8(path), error.message())};
    }

    auto temporary{path};
    temporary += std::format(".{:x}.tmp", std::random_device{}());
    std::ofstream output{temporary, std::ios::binary | std::ios::noreplace};
    if (!output) {
        return std::unexpected{std::format("Cannot create {}", path_to_utf8(temporary))};
    }

    output << text;
    output.close();
    if (output) {
        std::filesystem::rename(temporary, path, error);
        if (!error) {
            return {};
        }
    }

    std::error_code ignored;
    std::filesystem::remove(temporary, ignored);
    return std::unexpected{std::format(
        "Cannot save {}: {}", path_to_utf8(path), error ? error.message() : "write failed")};
}

auto path_to_utf8(std::filesystem::path const& path) -> std::string {
    auto const bytes{path.u8string()};
    return {reinterpret_cast<char const*>(bytes.data()), bytes.size()};
}
}
