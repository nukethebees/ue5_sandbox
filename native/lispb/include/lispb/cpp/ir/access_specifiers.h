#pragma once

#include <lispb/cpp/access.h>
#include <lispb/cpp/access_indentation.h>

#include <vector>

namespace lispb::codegen::ir {

struct AccessSpecifiers {
    std::vector<Access> access;
    std::vector<AccessIndentation> indentation;
};

} // namespace lispb::codegen::ir
