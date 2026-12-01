#pragma once

#include <lispb/indices.h>

#include <vector>
namespace slate_codegen::detail {

struct Values {
    std::vector<lispb::StringId> text;
};

}
