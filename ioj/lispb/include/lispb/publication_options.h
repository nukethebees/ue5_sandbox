#pragma once

#include <string_view>

namespace lispb {
struct PublicationOptions {
    std::string_view path_base;
    std::string_view output_root;
};
} // namespace lispb
