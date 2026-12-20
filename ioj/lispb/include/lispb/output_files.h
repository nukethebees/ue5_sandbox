#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace lispb {

struct OutputFiles {
    std::vector<std::filesystem::path> paths;
    std::vector<std::string> contents;
};

}
