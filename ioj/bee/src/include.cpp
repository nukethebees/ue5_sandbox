#include <bee/cpp/include.h>

#include <bee/cpp/include_style.h>
namespace bee::cpp {

auto include_is_system(std::string_view path, IncludeStyle style) -> bool {
    if (style != IncludeStyle::inferred) {
        return style == IncludeStyle::system;
    }

    auto const slash{path.find_last_of('/')};
    return !path.substr(slash == std::string_view::npos ? 0 : slash + 1).contains('.');
}
}
