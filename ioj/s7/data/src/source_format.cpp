#include <ioj/s7/source_format.h>

#include <ioj/require.h>

#include <charconv>
#include <cmath>
#include <system_error>

namespace ioj::s7 {
auto format_real(double const value, RealBuffer& buffer) -> std::string_view {
    if (std::isnan(value)) {
        return literals::nan;
    }
    if (std::isinf(value)) {
        return std::signbit(value) ? literals::negative_infinity : literals::positive_infinity;
    }

    auto [end, error]{std::to_chars(buffer.data(), buffer.data() + buffer.size() - 2, value)};
    require(error == std::errc{}, "Cannot format real");
    if (std::string_view{buffer.data(), end}.find_first_of(".eE") == std::string_view::npos) {
        *end++ = '.';
        *end++ = '0';
    }
    return {buffer.data(), end};
}
}
