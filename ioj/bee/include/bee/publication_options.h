#pragma once

#include <string_view>

namespace bee {
struct PublicationOptions {
    std::string_view path_base;
    std::string_view output_root;
};
} // namespace bee
