#pragma once

#include <lispb/schema/declarations/module_handle.h>

#include <vector>

namespace lispb {

class Declarations;

struct Manifest {
    int schema_version;
    Declarations& declarations;
    std::vector<ModuleHandle> modules;
};

} // namespace lispb
