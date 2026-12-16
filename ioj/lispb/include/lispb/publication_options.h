#pragma once

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace lispb {
struct PublicationOptions {
    std::filesystem::path path_base;
    std::filesystem::path output_root;
    std::string entry;
    std::vector<std::filesystem::path> output_roots;
    std::set<std::string> entries;
};
} // namespace lispb
