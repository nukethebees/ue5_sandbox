#pragma once

#include <string>
#include <string_view>

namespace ioj::profiles {
auto make_profile_id() -> std::string;
auto valid_profile_file_id(std::string_view value) -> bool;

inline auto profile_display_name(std::string_view const id) -> std::string_view {
    auto const separator{id.rfind("--")};
    if (separator == std::string_view::npos || separator == 0 || id.size() - separator != 34) {
        return id;
    }

    auto const suffix{id.substr(separator + 2)};
    return suffix.find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos
             ? id.substr(0, separator)
             : id;
}
}
