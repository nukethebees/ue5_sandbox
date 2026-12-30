#pragma once

#include <ioj/file_manager.h>
#include <ioj/virtual_array.h>

#include <string>

namespace lispb {

struct OutputFiles {
    ioj::FileManager files;
    ioj::VirtualArray<ioj::FileId> paths;
    ioj::VirtualArray<std::string> contents;
};

}
