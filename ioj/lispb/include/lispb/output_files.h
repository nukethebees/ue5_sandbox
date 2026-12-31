#pragma once

#include <ioj/file_manager.h>
#include <ioj/index_span.h>
#include <ioj/string_storage.h>
#include <ioj/virtual_array.h>

namespace lispb {

struct OutputFiles {
    ioj::FileManager files;
    ioj::VirtualArray<ioj::FileId> paths;
    ioj::VirtualArray<ioj::IndexSpan> contents;
    ioj::StringStorage storage;
};

}
