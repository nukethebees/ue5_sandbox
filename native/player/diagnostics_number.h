#pragma once

#include <format>
#include <string>

namespace ioj {
template <typename T>
auto diagnostics_number(T value, std::format_string<T&> format = "{}") -> std::string {
    auto text{std::format(format, value)};
    auto const first{text.find_first_of("0123456789")};
    if (first == std::string::npos) {
        return text;
    }

    auto end{text.find_first_not_of("0123456789", first)};
    if (end == std::string::npos) {
        end = text.size();
    }
    while (end - first > 3) {
        end -= 3;
        text.insert(end, 1, ',');
    }
    return text;
}
}
