#include <lispb/declaration_names.h>

#include <ioj/ascii.h>

#include <algorithm>
#include <string>
#include <string_view>

namespace lispb {
auto pascal_case(std::string_view name) -> std::string {
    std::string result;
    result.reserve(name.size());
    bool initial{true};
    for (auto const character : name) {
        if (character == '-') {
            initial = true;
        } else {
            result += initial ? ioj::toupper(character) : character;
            initial = false;
        }
    }

    return result;
}

auto snake_case(std::string_view name) -> std::string {
    std::string result{name};
    std::ranges::replace(result, '-', '_');
    return result;
}

}
