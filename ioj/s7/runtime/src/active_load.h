#pragma once

#include "load_token.h"
#include <ioj/file_manager.h>

namespace ioj::s7::detail {
enum class ModuleMatch { No, Yes };

struct ActiveLoad {
    LoadToken token;
    FileId file;
    ModuleMatch match{ModuleMatch::No};
};
}
