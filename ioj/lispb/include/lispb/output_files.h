#pragma once

#include <ioj/file_manager.h>

#include <string>
#include <vector>

namespace lispb {

struct OutputFiles {
    ioj::FileManager files;
    std::vector<ioj::FileId> paths;
    std::vector<std::string> contents;
};

}
