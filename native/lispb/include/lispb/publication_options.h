#pragma once

#include <filesystem>

namespace lispb {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct PublicationOptions {
    std::filesystem::path path_base;
    std::filesystem::path output_root;
    bool track_outputs{true};
    bool check_only{false};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
} // namespace lispb
