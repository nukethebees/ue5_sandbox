#pragma once

#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace ioj {
inline void log_error(std::string_view const message) noexcept {
    std::fwrite(message.data(), 1, message.size(), stderr);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

[[noreturn]] inline void fatal_error(std::string_view const message) noexcept {
    log_error(message);
    std::abort();
}
}
