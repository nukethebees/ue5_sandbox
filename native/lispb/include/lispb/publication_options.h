#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace lispb {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct PublicationOptions {
    std::filesystem::path path_base;
    std::filesystem::path output_root;
    std::string entry;
    std::vector<std::filesystem::path> output_roots;
    std::map<std::string, std::string> entry_registries;
    bool check_only{false};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
} // namespace lispb
