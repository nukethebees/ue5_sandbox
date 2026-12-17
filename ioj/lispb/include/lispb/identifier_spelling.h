#pragma once

#include <algorithm>
#include <cctype>
#include <string_view>

namespace lispb {

[[nodiscard]] inline auto is_identifier_spelling(std::string_view const value) noexcept -> bool {
    if (value.empty() ||
        !(std::isalpha(static_cast<unsigned char>(value.front())) || value.front() == '_')) {
        return false;
    }

    return std::ranges::all_of(value.substr(1),
                               [](unsigned char ch) { return std::isalnum(ch) || ch == '_'; });
}

[[nodiscard]] inline auto is_qualified_identifier_spelling(
    std::string_view value,
    bool (*component_predicate)(std::string_view) noexcept = is_identifier_spelling) noexcept
    -> bool {
    while (true) {
        auto const separator{value.find("::")};
        if (!component_predicate(value.substr(0, separator))) {
            return false;
        }

        if (separator == value.npos) {
            return true;
        }

        value.remove_prefix(separator + 2);
    }
}

}
